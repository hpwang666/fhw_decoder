#ifndef _HTTPSERVER_H
#define _HTTPSERVER_H
#include <stdint.h>
#include "connet.h"
#include "util.h"

/* HTTP Method */
#define		METHOD_ERR			0				/**< Error Method. */
#define		METHOD_GET			1				/**< GET Method.   */
#define		METHOD_HEAD			2				/**< HEAD Method.  */
#define		METHOD_POST			3				/**< POST Method.  */

/* HTTP GET Method */
#define		PTYPE_ERR			0				/**< Error file. */
#define		PTYPE_HTML			1				/**< HTML	file.  */
#define		PTYPE_GIF			2				/**< GIF	file.  */
#define		PTYPE_TEXT			3				/**< TEXT file.  */
#define		PTYPE_JPEG			4				/**< JPEG file.  */
#define		PTYPE_FLASH			5				/**< FLASH file. */
#define		PTYPE_MPEG			6				/**< MPEG file.  */
#define		PTYPE_PDF			7				/**< PDF file.   */
#define		 PTYPE_SCRIPT       8				/**< script file.   */

/* HTML Doc. for ERROR */
#define ERROR_HTML_PAGE "HTTP/1.1 404 OK\r\nContent-Type: text/html\r\nConnection: close\r\nContent-Length: 78\r\n\r\n<HTML>\r\n<BODY>\r\nSorry, the page you requested was not found.\r\n</BODY>\r\n</HTML>\r\n\0"

#define ERROR_REQUEST_PAGE "HTTP/1.1 400 OK\r\nContent-Type: text/html\r\nConnection: close\r\nContent-Length: 50\r\n\r\n<HTML>\r\n<BODY>\r\nInvalid request.\r\n</BODY>\r\n</HTML>\r\n\0"

/* Response header for HTML*/
#define RES_HTMLHEAD_OK	"HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\nContent-Length: "


/* Response header for SCRIPT*/
#define RES_SCRIPTHEAD_OK	"HTTP/1.1 200 OK\r\nContent-Type: application/javascript\r\nConnection: close\r\nContent-Length: "

/* Response head for TEXT */
#define RES_TEXTHEAD_OK	"HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nConnection: close\r\nContent-Length: "

/* Response head for GIF */
#define RES_GIFHEAD_OK	"HTTP/1.1 200 OK\r\nContent-Type: image/gif\r\nConnection: close\r\nContent-Length: "

/* Response head for JPEG */
#define RES_JPEGHEAD_OK	"HTTP/1.1 200 OK\r\nContent-Type: image/jpeg\r\nConnection: close\r\nContent-Length: "		

/* Response head for FLASH */
#define RES_FLASHHEAD_OK "HTTP/1.1 200 OK\r\nContent-Type: application/x-shockwave-flash\r\nConnection: close\r\nContent-Length: "

/* Response head for MPEG */
#define RES_MPEGHEAD_OK "HTTP/1.1 200 OK\r\nContent-Type: video/mpeg\r\nConnection: close\r\nContent-Length: "	

/* Response head for PDF */
#define RES_PDFHEAD_OK "HTTP/1.1 200 OK\r\nContent-Type: application/pdf\r\nConnection: close\r\nContent-Length: "

/* Response head for JSON API */
#define RES_JSONHEAD_OK "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nAccess-Control-Allow-Origin: *\r\nContent-Length: "

//digital I/O out put control result response
#define DOUT_RES_1  "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 1\r\n\r\n1"
#define DOUT_RES_0  "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 1\r\n\r\n0"

#define MAX_URI_SIZE	4096 //(TX_RX_MAX_BUF_SIZE/2 - sizeof(char)*2)		
#define WRITE_BUF_SIZE  (32 * 1024)  /**< 发送缓冲区大小 */

/**
 @brief 	Structure of HTTP REQUEST 
 */

typedef struct http_request_st *http_request_t;
struct http_request_st
{
  pool_t   pool;                    /**< 该连接专属的内存池 */
  uint8_t  METHOD;                  /**< request method(METHOD_GET...). */
  uint8_t  TYPE;                    /**< request type(PTYPE_HTML...).   */
  char     URI[MAX_URI_SIZE];       /**< 原始请求头暂存区 */
  int      contentLen;
  int      headLen;
  int      pkgLen;
  u_char   tx_buf[MAX_URI_SIZE];    /**< 响应头拼装临时缓冲区 */
  /* 发送缓冲区：内嵌 buf_st 控制头 + 固定 32K 数据区，无需额外堆分配 */
  struct buf_st writeBuf;
  u_char        writeBuf_heap[WRITE_BUF_SIZE];
  /* 大文件分次发送状态 */
  FILE     *send_fp;                /**< 大文件发送句柄，NULL 表示无待发文件 */
  uint32_t  send_remain;            /**< 文件剩余未发字节数 */
  /* 文件上传状态 */
  FILE     *fileup_fp;              /**< 上传文件句柄，非NULL表示正在上传 */
  uint32_t fileup_size;             /**< 文件正文大小 */
  uint32_t fileup_written;          /**< 已写入字节数 */
  uint32_t fileup_body_offset;      /**< 文件正文起点在首包中的偏移(相对URI起始) */
  char     fileup_name[64];         /**< 上传的文件名 */
};

void unescape_http_url(char * url);								/* convert escape character to ascii */

int parse_http_request(http_request_t , u_char *,uint32_t);			/* parse request from peer */
	
void make_http_response_head(u_char *, uint8_t, uint32_t);	/* make response header */

unsigned char* get_http_param_value(char* uri, char* param_name);/* get the user-specific parameter value */

int proc_http(conn_t c, uint8_t * buf,uint32_t len);



#endif
