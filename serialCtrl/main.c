#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>

#include "zlog.h"
#include "queue.h"
#include <env.h>
#include "hikisapi.h"
#include "httpclient.h"

#include <uart.h>
#include <ptz.h>
#include "connet.h"
#include "voProcess.h"
#include "udpServer.h"
#include "plcBus.h" 

#include "hik_event.h"
#include "osal.h"
#include "autoTask.h"


#undef LOG_HANDLE
#define LOG_HANDLE
#ifdef  LOG_HANDLE
	#define log_info(...) zlog_info(env->zc,__VA_ARGS__)
	#define log_err(...)  zlog_error(env->zc,__VA_ARGS__)
#else
	#define log_info(...) printf(__VA_ARGS__);printf("\r\n")
	#define log_err(...) printf(__VA_ARGS__);printf("\r\n")
#endif

loop_ev env;

static void on_sig_term(int sig);

void *_mainLoop(void  *arg)  
{  
	loop_ev ev = (loop_ev)arg;
	char data[256];//we define offset=0 channel,
				//offset=1 cmd
				//offset=2 start/stop
	struct custom_st custom;
	while(ev->uart_running)
	{
		if(4==serialRecv(ev->serialFd,data)){
			switch (data[1]){
				case 0x1a:
				case 0x2a:
				case 0x4a:
				case 0x6a:
				case 0x8a:
				case 0x9a:
				case 0xfa:
					ev->voType = data[1]	;//存储是为了判断单画面下操作PTZ
					ev->channel = data[2]-0x80;//多画面下4-1 4-2 ...
					custom.ch = ev->channel;
					custom.cmd = ev->voType;
					custom.stop = data[3];//在这里没有用
					queue_push(ev->voQueue,1,sizeof(struct custom_st),&custom);
					//保存手动指令
					ev->serialCustom.ch = ev->channel;
					ev->serialCustom.cmd = ev->voType;
					ev->serialCustom.stop = data[3];//在这里没有用
					break;
				case 0x0a:
					custom.ch = ev->channel;
					if(data[2]==0){
						custom.cmd = ev->lastCmd;	
						custom.stop = 1;
					}
					else{
						custom.cmd = data[2]*4+data[3]-0x80;
						custom.stop = 0;
						ev->lastCmd = custom.cmd;
					}
					if(ev->voType ==0x1a)//必须是单画面下
						queue_push(ev->ptzQueue,0,sizeof(struct custom_st),&custom);
					break;
				default:
					printf("get invalid data %02x\r\n",data[1]);
					break;
			}
		}	
	}
	return 0;
}  

void *_voLoop(void  *arg)
{
	int ret;
	conn_t lc ,decConn;
	msec64 t,delta=0;
	queueNode_t tmp;

	loop_ev ev = (loop_ev)arg;
	printf("vo loop start...\r\n");
	init_conn_queue();
	init_timer();
	init_epoll();


	ret = connect_peer("127.0.0.1",10000,&decConn);
	decConn->data = NULL;//传入参数
	if(ret == AIO_AGAIN){
		decConn->read->handler = rtsp_connect_handler;
		decConn->write->handler = rtsp_connect_handler;//write超时函数
		add_timer(decConn->write, 1000);//加入定时器去判断
	}
	if(ret == AIO_OK);


	lc = create_listening_udp(11000);
	init_udp_conn(lc,ev);

	create_alarm_client(ev);//用于给报警主机推送报警信息
	create_event_server(ev);//用于接收海康报警主机的推送信息
	

	if(ev->protocol){
		initPlcBus();
	}
	while(ev->vo_running)
	{
		t = find_timer();
		process_events(t,1);
		if(get_current_ms() -delta) {
			expire_timers();
			delta = get_current_ms();
		}

		osalRunSystem();
		tmp = queue_get(ev->voQueue);
		if(tmp){
			transVo(ev,decConn,(custom_t)tmp->data);
			queue_cache(ev->voQueue,tmp);
		} 
	
	}
	osalStartTimerEx(1,GPIO0_2_CLOSE,0);
	osalRunSystem();
	osalFree();
	releasePlcBus();
	free_event_server();
	free_all_conn();
	free_timer();
	free_epoll();
	return 0;
}

void *_httpLoop(void  *arg)
{
	loop_ev ev = (loop_ev)arg;
	queueNode_t tmp;
	while(ev->http_running)
	{
		usleep(30000);
		tmp = queue_get(ev->ptzQueue);
		if(tmp){
			transCmd(ev,(custom_t)tmp->data);
			queue_cache(ev->ptzQueue,tmp);
		} 
	}
	return 0;
}


loop_ev init (void)
{
	int i =0;
	loop_ev ev;
	struct custom_st custom;
	ev = (loop_ev)calloc(1,sizeof(struct _loop_ev));

#ifdef  LOG_HANDLE
	int rc= zlog_init("/mnt/usr/zlog.conf");
	if(rc){
		printf("init zlog failed \r\n");
		exit(-1);
	}
	ev->zc=zlog_get_category("my_cat");
	if(!ev->zc){
		printf("get cat failed\r\n")	;
		zlog_fini();
		exit(-1);
	}
#endif
	ev->camConn = (camConnection)calloc(32,sizeof(struct _camConnection));
	for(i=0;i<32;i++)
	{
		ev->camConn[i].channel = i;
	}
	getChnnelInfo(ev);
	
	ev->serialFd = initSerial();
	ev->uart_running = 1;
	ev->vo_running =1 ;
	ev->http_running = 1;
	
	ev->poolList  = create_pool_list();
	ev->ptzQueue=queue_new(16,sizeof(struct custom_st ));
	ev->voQueue=queue_new(16,sizeof(struct custom_st ));
	ev->eventQueue= queue_new(8,sizeof(struct event2plc_st));
	
	custom.ch = 0;
	custom.cmd = 0x4a;
	custom.stop = 0;//在这里没有用
	queue_push(ev->voQueue,1,sizeof(struct custom_st),&custom);

	ev->serialCustom.ch = 0;
	ev->serialCustom.cmd = 0x4a;
	ev->serialCustom.stop = 0;//在这里没有用

	pthread_create(&ev->uart_worker, NULL, _mainLoop, ev);
	pthread_create(&ev->vo_worker, NULL, _voLoop, ev);
	pthread_create(&ev->http_worker, NULL, _httpLoop, ev);
	
	pthread_mutex_init(&ev->mutex, NULL);
	pthread_mutex_init(&ev->mutex_cmd, NULL);

	osalInitEnv();
	osalAddTask(osal_auto_vo,OSALSTART);
	osalAddTask(osal_set_io,OSALSTART);
	
	return ev;
}

void clean(loop_ev ev)
{
	pthread_mutex_destroy(&ev->mutex);
	closeSerial(ev->serialFd);
	free(ev->camConn);
	queue_free(ev->ptzQueue);
	queue_free(ev->voQueue);
	queue_free(ev->eventQueue);
#ifdef  LOG_HANDLE
	zlog_fini();
#endif
	free(ev);
}
static void on_sig_term(int sig)
{
	env->uart_running = 0;
	env->vo_running =0 ;
	env->http_running =0;
	printf("term......\n\r");
}

int main()
{
	
	env = init();
	log_info("\n\n\n\n>>>>>hello fhjt<<<<<\n\n");
	signal(SIGTERM, on_sig_term);
	signal(SIGQUIT, on_sig_term);
	signal(SIGINT, on_sig_term);
	
	pthread_join(env->uart_worker, NULL);
	pthread_join(env->http_worker, NULL);
	pthread_join(env->vo_worker, NULL);
	clean(env); 
	
	return 0;
}
