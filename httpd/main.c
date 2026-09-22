
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <signal.h>


#include "httpServer.h"
#include "connet.h"

/* 全局内存池列表，供 httpServer.c 中 json 操作使用 */
poolList_t g_pool_list = NULL;
static int rtsp_connect_handler(event_t ev);
static int rtsp_reconnect_peer(event_t ev);
static int got_sig_term = 0;
static void on_sig_term(int sig)
{
	got_sig_term = 1;
	printf("term......\n\r");
}

int sig_ignore();

/* 释放 http_request 相关资源（writeBuf、send_fp、pool），并置空 c->data */
static void cleanup_http_request(conn_t c)
{
	http_request_t req = (http_request_t)c->data;
	if(!req) return;
	if(req->fileup_fp){ fclose(req->fileup_fp); req->fileup_fp = NULL; }
	if(req->send_fp){ fclose(req->send_fp); req->send_fp = NULL; }
	destroy_pool(req->pool);
	c->data = NULL;
}
		
int server_read_handle(event_t ev)
{
	int r;
	
	conn_t c = (conn_t)ev->data;
	buf_t buf=c->readBuf;
	if (ev->timedout) {//数据读取超时
        printf("READ:read timeout");
		cleanup_http_request(c);
		close_conn(c);
		return AIO_ERR;
    }
	do{
		buf_extend(buf, 4096);
		r = c->recv(c,buf->tail,2048);
		if(r<=0){
			if(r==0){
				/* 连接关闭 */
				cleanup_http_request(c);
				close_conn(c);
				printf("peer conn closed:%s:%d\n",c->peer_ip,c->peer_port);
			}
			else handle_read_event(ev);
		}
		else{
			buf->size += r;
			buf->tail += r;
			//printf("recv>>%d :%s\n",r,buf->head);
			if(0==proc_http(c, buf->head,r)){
				/* 响应发送完毕，主动关闭连接（Connection: close） */
				cleanup_http_request(c);
				buf_consume(buf, r);
				close_conn(c);
				printf(">>>>done\r\n");
				return 0;
			}
			buf_consume(buf, r);
			if(ev->ready){
				printf("ready\n");
				//handle_read_event(ev);//此句注销后，必须用while循环将缓冲区的数据读完，这样好处就是  减少了event触发次数。
			}
		}
	}while(ev->ready);
	
	//add_timer(c->read, 6000);
	//handle_read_event(ev);//此句只有在缓存数据没读完才会触发，以上的循环已经把数据读完了
	return 0;
}

/* 未发完时的重试间隔(ms) */
#define WRITE_RETRY_MS  2

int server_write_handle(event_t ev)
{
	int n;
	conn_t c = (conn_t)ev->data;
	http_request_t req = (http_request_t)c->data;
	buf_t wb;

	if(!req) return 0;			/* 连接已被清理 */
	wb = &req->writeBuf;

	if(ev->timedout){
		/* 定时器路径：由 expire_timers 直接调用，返回后不会被
		 * del_event(wev,0,CLOSE_EVENT) 清 active，所以这里注册的写事件
		 * 能保留下来，之后由 fd 真正可写来驱动发送
		 * （对已可写的 socket 执行 EPOLL_CTL_MOD 会立即触发 EPOLLOUT）*/
		ev->timedout = 0;
		add_event(c->write, WRITE_EVENT);
		return 0;
	}
	if(ev->timer_set) del_timer(ev);	/* EPOLLOUT 先到，撤掉待触发的定时器 */

	for(;;){
		/* 先把 writeBuf 里的数据尽量发出去 */
		while(c->write->ready && wb->size){
			size_t chunk = (wb->size >= 4096) ? 4096 : wb->size;
			errno = 0;
			n = c->send(c, (u_char *)wb->head, chunk);
			if(n > 0){
				buf_consume(wb, n);
				continue;
			}
			/* n<=0：_send 已清零 ready。区分暂时不可写和真错误 */
			if(errno && errno != EAGAIN && errno != EINTR){
				printf("send failed:%s:%d errno=%d\r\n", c->peer_ip, c->peer_port, errno);
				cleanup_http_request(c);
				close_conn(c);
				return AIO_ERR;		/* 对端已断，不再重试 */
			}
			break;					/* EAGAIN：等下次可写 */
		}

		if(wb->size > 0){
			/* 没发完。EPOLLOUT 路径下 add_event 会被随后的 del_event 清掉，
			 * 所以先挂定时器过渡，到期后在 timedout 分支重新注册写事件 */
			add_timer(c->write, WRITE_RETRY_MS);
			return 0;
		}

		/* writeBuf 已空，看文件是否还有剩余数据需要读 */
		if(req->send_fp && req->send_remain > 0){
			uint32_t to_read = req->send_remain;
			if(to_read > wb->capacity - 64)
				to_read = wb->capacity - 64;
			buf_init(wb);
			uint32_t got = fread(wb->tail, 1, to_read, req->send_fp);
			if(got == 0){
				/* 读不出数据，避免空转 */
				fclose(req->send_fp);
				req->send_fp = NULL;
				req->send_remain = 0;
				break;
			}
			wb->tail += got;
			wb->size += got;
			req->send_remain -= got;
			if(req->send_remain == 0){
				fclose(req->send_fp);
				req->send_fp = NULL;
			}
			/* 继续 for 循环，把刚读的数据发出去 */
			continue;
		}

		/* 全部发送完毕 */
		break;
	}

	cleanup_http_request(c);
	close_conn(c);
	printf(">>>>done\r\n");
	return 0;
}


int init_accepted_conn(conn_t c,void *arg)
{
	/* 每个连接分配独立的内存池，再从池中分配 http_request_st */
	pool_t pool = get_pool(g_pool_list, DEFAULT_POOL_SIZE);
	if (!pool) {
		printf("get_pool failed\r\n");
		close_conn(c);
		return -1;
	}
	http_request_t req = (http_request_t)pcalloc(pool, sizeof(struct http_request_st));
	req->pool = pool;
	req->send_fp = NULL;
	req->send_remain = 0;
	/* 初始化内嵌发送缓冲区，指向同结构体内的固定数组 */
	req->writeBuf.heap     = req->writeBuf_heap;
	req->writeBuf.head     = req->writeBuf_heap;
	req->writeBuf.tail     = req->writeBuf_heap;
	req->writeBuf.capacity = WRITE_BUF_SIZE;
	req->writeBuf.size     = 0;

	c->read->handler = server_read_handle;
	c->write->handler = server_write_handle;
	c->data = req;
	printf("Acceped,client=%s:%d peer=%s:%d\n", c->local_ip,c->local_port,c->peer_ip,c->peer_port);
	add_event(c->read,READ_EVENT);
	
	return 0;
}

int main()
{
	conn_t lc;
	msec64 t,delta=0;
	
	signal(SIGTERM, on_sig_term);
	signal(SIGQUIT, on_sig_term);
	signal(SIGINT, on_sig_term);
	
	
	sig_ignore();

	/* 初始化全局内存池列表 */
	g_pool_list = create_pool_list();

	init_conn_queue();
	init_timer();
	init_epoll();
	printf(" Firmware compile time:%s %s\r\n",__DATE__,__TIME__);
	
	lc = create_listening(80);
	lc->ls_handler = init_accepted_conn;
	lc->ls_arg = NULL; /* 每个连接在 init_accepted_conn 中独立从池分配 http_request_st */
	
	//int bReuseaddr=1;
	//setsockopt(lc->fd,SOL_SOCKET ,SO_REUSEADDR,(const char*)&bReuseaddr,sizeof(int));

	while(!got_sig_term)
	{
		t = find_timer();
		process_events(t,1);
		if(get_current_ms() -delta) {
			expire_timers();
			delta = get_current_ms();
		}
	}
	
	close_conn(lc);
	free_all_conn();
	free_timer();
	free_epoll();
	
	/* 释放全局内存池列表 */
	free_pool_list(g_pool_list);
	
	return 0;
}

static int rtsp_connect_handler(event_t ev)
{
    conn_t      c;
    //ngx_stream_session_t  *s;

    c = ev->data;
    //rtspClient_t rc = c->data;

    if (ev->timedout) {
        printf("CONN:conn timeout\r\n");
		ev->timedout = 0;
		if(AIO_AGAIN == rtsp_reconnect_peer(ev)){
			return AIO_AGAIN;
		}
    }
	
    if (test_connect(c) != AIO_OK) {//handled  by wev->handler
        printf("TEST_CONN:conn failed\r\n");
        return AIO_ERR;
    }
	
	if( -1  == set_conn_info(c)) {
		return AIO_ERR;
	}
	del_timer(c->write);
	printf("Connected,client=%s:%d peer=%s:%d\n", c->local_ip,c->local_port,c->peer_ip,c->peer_port);
	
	c->write->ready = 1;//可写
	add_event(c->read,READ_EVENT);
	c->read->handler =server_read_handle;
	c->write->handler = server_write_handle;
	
	return 0;
}


static int rtsp_reconnect_peer(event_t ev)
{
	struct sockaddr_in sa;
	int rc;
	conn_t      c;
	c = ev->data;
	
	if (c->read->timer_set)  del_timer(c->read); 
    if (c->write->timer_set) del_timer(c->write);       
	if (c->read->active) 	del_event(c->read,0,CLOSE_EVENT);	
	if (c->write->active ) 	del_event(c->write,0,CLOSE_EVENT);
	if(-1 != c->fd)	 {close(c->fd); c->fd =-1;} //注意，close fd 之后，所有的epoll  event 都失效了
	buf_init(c->readBuf);
	
	sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = inet_addr(c->peer_ip);	
    sa.sin_port = htons(c->peer_port);			
	
    if((c->fd = socket(AF_INET,SOCK_STREAM,0)) < 0) return -1;

	nonblocking(c->fd);
	keepalive(c->fd);
	
    rc = connect(c->fd,(struct sockaddr*)&sa, sizeof(struct sockaddr_in));
	
    if(rc == 0)
    {
        printf("RECONN:already ok?");
		add_event(c->read, READ_EVENT);
		return AIO_OK;
    }
	
	if(rc == -1 && (CONN_WOULDBLOCK || CONN_INPROGRESS))//非阻塞都会执行到这一步
    {
        printf("RECONN:need check\r\n");
		c->write->handler = rtsp_connect_handler;
		add_event(c->write, WRITE_EVENT);
		add_timer(c->write, 5000);
		return AIO_AGAIN;
    }
	
	//free_rtsp_clients(c->data);
	return AIO_ERR;
}


int sig_ignore()
{
	struct sigaction sa;
	sa.sa_handler = SIG_IGN;
	sa.sa_flags = 0;
	sigemptyset(&sa.sa_mask);
	sigaction(SIGPIPE, &sa, 0);
	return 0;
}
