#include <stdlib.h>
#include <stdio.h>

#include "env.h"
#include "autoTask.h"
#include "osal.h"

extern loop_ev	env;

#undef LOG_HANDLE
#define LOG_HANDLE
#ifdef  LOG_HANDLE
	#define log_debug(...) zlog_debug(env->zc,__VA_ARGS__)
	#define log_info(...) zlog_info(env->zc,__VA_ARGS__)
	#define log_err(...)  zlog_error(env->zc,__VA_ARGS__)
#else
	#define log_debug(...) printf(__VA_ARGS__);printf("\r\n")
	#define log_info(...) printf(__VA_ARGS__);printf("\r\n")
	#define log_err(...) printf(__VA_ARGS__);printf("\r\n")
#endif


#define GPIO_NUM "2"  
#define GPIO_PATH "/sys/class/gpio/"

//配置的是GPIO0_2
static int write_file(const char *path, const char *val) {
    int fd = open(path, O_WRONLY);
    if (fd < 0) { perror(path); return -1; }
    if (write(fd, val, strlen(val)) < 0) { perror("write"); close(fd); return -1; }
    close(fd);
    return 0;
}

int osal_auto_vo(int task_id,int events)
{
	int do_event = events;
	
	if( events & OSALSTART){
		printf("****osal start****\r\n");
		do_event ^= OSALSTART;
	}
	if ( events & OSAL_VO )
	{
		log_debug("do auto vo");
        queue_push(env->voQueue,1,sizeof(struct custom_st),&(env->serialCustom));
        do_event ^= OSAL_VO;
	}
	
	return do_event;
}


int osal_set_io(int task_id,int events)
{
	int do_event = events;
	char path[128];
	static int fd;
	static int io=0;//0为低 1 为高
	if( events & OSALSTART){
		if (write_file(GPIO_PATH "export", GPIO_NUM) < 0) {
        /* 已导出时 busy，可忽略继续 */
    	}
		/* 2. 设置方向为输出 */
		snprintf(path, sizeof(path), GPIO_PATH "gpio%s/direction", GPIO_NUM);
		if (write_file(path, "out") < 0) return 1;

		snprintf(path, sizeof(path), GPIO_PATH "gpio%s/value", GPIO_NUM);
		fd = open(path, O_WRONLY);
		if (fd < 0) { perror("open value"); return 1; }
	
		do_event ^= OSALSTART;
	}

	if( events & GPIO0_2_CLOSE){
		if(io==0){
			if (write(fd, "1", 1) < 0) perror("set high");
			printf("set high before close\r\n");
		}
		
		close(fd);
		/* 4. 取消导出 */
		write_file(GPIO_PATH "unexport", GPIO_NUM);
		do_event ^= GPIO0_2_CLOSE;
	}

	if ( events & GPIO0_2_ON )
	{
		printf("io set on \r\n");
		if (write(fd, "1", 1) < 0) perror("set high");
		io=1;
        do_event ^= GPIO0_2_ON;
	}

	if ( events & GPIO0_2_OFF )
	{
		printf("io set off \r\n");
		if (write(fd, "0", 1) < 0) perror("set low");
		io=0;
        do_event ^= GPIO0_2_OFF;
	}
	
	if ( events & GPIO0_2_100MS )
	{
		osalStartTimerEx(task_id,GPIO0_2_OFF,0);
		osalStartTimerEx(task_id,GPIO0_2_100MS_DONE,50);
        do_event ^= GPIO0_2_100MS;
	}
	if ( events & GPIO0_2_100MS_DONE )
	{
		osalStartTimerEx(task_id,GPIO0_2_ON,0);
		osalStartTimerEx(task_id,GPIO0_2_100MS,150);
        do_event ^= GPIO0_2_100MS_DONE;
	}
	if ( events & GPIO0_2_300MS )
	{
		osalStartTimerEx(task_id,GPIO0_2_OFF,0);
		osalStartTimerEx(task_id,GPIO0_2_300MS_DONE,100);
        do_event ^= GPIO0_2_300MS;
	}
	if ( events & GPIO0_2_300MS_DONE )
	{
		osalStartTimerEx(task_id,GPIO0_2_ON,0);
		osalStartTimerEx(task_id,GPIO0_2_300MS,800);
        do_event ^= GPIO0_2_300MS_DONE;
	}
	if ( events & GPIO0_2_300MS_CANCEL )
	{
		printf("try to set high with GPIO0_2_300MS_CANCEL\r\n");
		osalStartTimerEx(task_id,GPIO0_2_ON,300);
		osalClearTaskEvent(task_id,GPIO0_2_300MS);
		osalClearTaskEvent(task_id,GPIO0_2_300MS_DONE);
        do_event ^= GPIO0_2_300MS_CANCEL;
	}
	if ( events & GPIO0_2_100MS_CANCEL )
	{
		printf("try to set high with GPIO0_2_100MS_CANCEL\r\n");
		osalStartTimerEx(task_id,GPIO0_2_ON,300);
		osalClearTaskEvent(task_id,GPIO0_2_100MS);
		osalClearTaskEvent(task_id,GPIO0_2_100MS_DONE);
        do_event ^= GPIO0_2_100MS_CANCEL;
	}
	return do_event;
}