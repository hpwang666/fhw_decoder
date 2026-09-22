#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <signal.h>
#include "httpConfig.h" 
#include "httpServer.h"

#include <sqlite3.h>
#include <time.h>
#include "connet.h"

/* 全局内存池列表，由 main 初始化 */
extern poolList_t g_pool_list;


#undef  _DEBUG
#define _DEBUG
#ifdef _DEBUG
	#define debug(...) printf(__VA_ARGS__)
#else
	#define debug(...)
#endif


#define tPrint(x) \
	snprintf(testPrint,1023,"%s",x);\
	printf(">>>%s\r\n",testPrint); 


uint8_t pub_buf[512];

#define INDEX_HTML "htdocs/index.html"
#define SCENE_HTML "htdocs/scene.html"
JSONPOST_CFG json_config;//解码器的配置信息

uint8_t login_flag = 0;

void make_post_config_json(char* buf, JSONPOST_CFG config_msg)
{
	char address[32][32];
	char sel[32];
	char plcCtrl[3][64];
	char version[128];
	u_char muxt4=0;
	u_char dec=0;
	char passwd[32];
	char alarm_ip[32];
	int alarmPort=0;
	int eventType=0;
	int hik_p=0;
	int hik_t=0;
	char plcAddr[32];
	int plcPort=0;
	int r0=0;
	int r1=0;
	int protocol=0;
	sqlite3 * db = NULL;
	int result;
	int i=0;
	sqlite3_stmt *stmt = NULL;
	char sql[128];
	char key[16];
	char selstr[2];

	memset(address, 0, sizeof(address));
	memset(sel, '1', sizeof(sel));
	memset(plcCtrl, 0, sizeof(plcCtrl));

	result = sqlite3_open( "/mnt/usr/ss.db",&db );
	if( result != SQLITE_OK )
	{
		printf("can not open the database %s\r\n",sqlite3_errmsg(db));
		sqlite3_close(db);
		sprintf(buf,"{\"code\":-1,\"msg\":\"db error\"}");
		return;
	}

	sprintf(sql,"select * from camera");
	result = sqlite3_prepare_v2(db, sql, strlen(sql), &stmt, NULL);
	if(result == SQLITE_OK) {
		while (SQLITE_ROW == sqlite3_step(stmt)) {
			int id = sqlite3_column_int(stmt, 0);
			if(id>=1 && id<=32) {
				sprintf(address[id-1],"%s",sqlite3_column_text(stmt, 1));
				sel[id-1]=*(sqlite3_column_text(stmt, 2)+strlen("/h264/ch"));
			}
		}
	}
	sqlite3_finalize(stmt);

	sprintf(sql,"select * from plc_ctrl where id <4");
	result = sqlite3_prepare_v2(db, sql, strlen(sql), &stmt, NULL);
	if(result == SQLITE_OK) {
		while (SQLITE_ROW == sqlite3_step(stmt)) {
			int id = sqlite3_column_int(stmt, 0);
			if(id>=1 && id<=3)
				sprintf(plcCtrl[id-1],"%s",sqlite3_column_text(stmt, 3));
		}
	}
	sqlite3_finalize(stmt);

	sprintf(sql,"select * from controller where id = 1");
	result = sqlite3_prepare_v2(db, sql, strlen(sql), &stmt, NULL);
	if(result == SQLITE_OK) {
		while (SQLITE_ROW == sqlite3_step(stmt)) {
			muxt4=sqlite3_column_int(stmt, 2);
			dec=sqlite3_column_int(stmt, 1);
			sprintf(version,"%s",sqlite3_column_text(stmt, 3));
			sprintf(passwd,"%s",sqlite3_column_text(stmt, 4));
		}
	}
	sqlite3_finalize(stmt);

	sprintf(sql,"select * from event where id = 1");
	result = sqlite3_prepare_v2(db, sql, strlen(sql), &stmt, NULL);
	if(result == SQLITE_OK) {
		while (SQLITE_ROW == sqlite3_step(stmt)) {
			sprintf(alarm_ip,"%s",sqlite3_column_text(stmt, 1));
			alarmPort=sqlite3_column_int(stmt, 2);
			eventType=sqlite3_column_int(stmt, 3);
			hik_p=sqlite3_column_int(stmt, 4);
			hik_t=sqlite3_column_int(stmt, 5);
		}
	}
	sqlite3_finalize(stmt);

	sprintf(sql,"select * from plc_info where id = 1");
	result = sqlite3_prepare_v2(db, sql, strlen(sql), &stmt, NULL);
	if(result == SQLITE_OK) {
		while (SQLITE_ROW == sqlite3_step(stmt)) {
			sprintf(plcAddr,"%s",sqlite3_column_text(stmt, 1));
			plcPort=sqlite3_column_int(stmt, 2);
			r0=sqlite3_column_int(stmt, 3);
			r1=sqlite3_column_int(stmt, 4);
			protocol=sqlite3_column_int(stmt, 5);
		}
	}
	sqlite3_finalize(stmt);
	sqlite3_close( db );

	/* 用 connet/util json 构建纯 JSON */
	pool_t pool = get_pool(g_pool_list, DEFAULT_POOL_SIZE);
	jsonContext_t ctx = json_initHooks(pool);
	json_st *root = json_createObject(ctx);
	for(i=0; i<32; i++){
		sprintf(key,"stream%d",i+1);
		json_addStringToObject(ctx, root, key, address[i]);
		sprintf(key,"sel%d",i+1);
		selstr[0]=sel[i]; selstr[1]=0;
		json_addStringToObject(ctx, root, key, selstr);
	}
	json_addStringToObject(ctx, root, "left", plcCtrl[0]);
	json_addStringToObject(ctx, root, "right", plcCtrl[1]);
	json_addStringToObject(ctx, root, "stop", plcCtrl[2]);
	json_addNumberToObject(ctx, root, "muxt4", muxt4);
	json_addNumberToObject(ctx, root, "dec", dec);
	json_addStringToObject(ctx, root, "cam_passwd", passwd);
	json_addStringToObject(ctx, root, "alarm_ip", alarm_ip);
	json_addNumberToObject(ctx, root, "alarm_port", alarmPort);
	json_addNumberToObject(ctx, root, "event_type", eventType);
	json_addNumberToObject(ctx, root, "hik_p", hik_p);
	json_addNumberToObject(ctx, root, "hik_t", hik_t);
	json_addStringToObject(ctx, root, "version", version);
	json_addStringToObject(ctx, root, "plc_addr", plcAddr);
	json_addNumberToObject(ctx, root, "plc_port", plcPort);
	json_addNumberToObject(ctx, root, "r0", r0);
	json_addNumberToObject(ctx, root, "r1", r1);
	json_addNumberToObject(ctx, root, "protocol", protocol);

	char *json_str = json_printUnformatted(ctx, root);
	strcpy(buf, json_str);
	destroy_pool(pool);
}


void make_get_scene_json(char* buf, JSONPOST_CFG config_msg)
{
	char cams[8][64];
	char name[8][64];
	sqlite3 * db = NULL;
	int result;
	sqlite3_stmt *stmt = NULL;
	char sql[128];
	char key[16];
	int i;

	memset(cams, 0, sizeof(cams));
	memset(name, 0, sizeof(name));

	result = sqlite3_open( "/mnt/usr/ss.db",&db );
	if( result != SQLITE_OK )
	{
		printf("can not open the database %s\r\n",sqlite3_errmsg(db));
		sqlite3_close(db);
		sprintf(buf,"{\"code\":-1,\"msg\":\"db error\"}");
		return;
	}
	sprintf(sql,"select * from plc_ctrl where id >3");
	result = sqlite3_prepare_v2(db, sql, strlen(sql), &stmt, NULL);
	if(result == SQLITE_OK) {
		while (SQLITE_ROW == sqlite3_step(stmt)) {
			int id = sqlite3_column_int(stmt, 0);
			if(id>=4 && id<=11) {
				sprintf(cams[id-4],"%s",sqlite3_column_text(stmt, 3));
				sprintf(name[id-4],"%s",sqlite3_column_text(stmt, 1));
			}
		}
	}
	sqlite3_finalize(stmt);
	sqlite3_close( db );

	pool_t pool = get_pool(g_pool_list, DEFAULT_POOL_SIZE);
	jsonContext_t ctx = json_initHooks(pool);
	json_st *root = json_createObject(ctx);
	for(i=0; i<8; i++){
		sprintf(key,"name%d",i+4);
		json_addStringToObject(ctx, root, key, name[i]);
		sprintf(key,"cams%d",i+4);
		json_addStringToObject(ctx, root, key, cams[i]);
	}
	char *json_str = json_printUnformatted(ctx, root);
	strcpy(buf, json_str);
	destroy_pool(pool);
}

/**
*@brief		从 POST body 中提取 JSON 字符串并解析
*@param		http_request：http请求结构体
*@param		ctx_out：输出 jsonContext_t，调用方用完后 destroy_pool 释放
*@return	json_st 对象指针，调用方通过 destroy_pool 释放整个池即可
*/
static json_st* parse_json_body(http_request_t http_request, jsonContext_t *ctx_out)
{
	char *body;
	char tmp_buf[10] = {0};
	uint16_t content_len = 0;

	mid(http_request->URI, "Content-Length: ", "\r\n", tmp_buf);
	content_len = atoi16(tmp_buf, 10);
	body = strstr(http_request->URI, "\r\n\r\n");
	if (!body) return NULL;
	body += 4;
	body[content_len] = 0;
	printf("JSON body: %s\r\n", body);

	pool_t pool = get_pool(g_pool_list, DEFAULT_POOL_SIZE);
	jsonContext_t ctx = json_initHooks(pool);
	*ctx_out = ctx;
	return json_parse(ctx, body);
}

/**
*@brief		从 json_st 对象中安全获取字符串值
*/
static const char* json_get_str(json_st *root, const char *key)
{
	json_st *item = json_getObjectItem(root, key);
	if (item && item->type == json_String && item->valuestring)
		return item->valuestring;
	return "";
}

/**
*@brief		从 json_st 对象中安全获取整数值
*/
static int json_get_int(json_st *root, const char *key)
{
	json_st *item = json_getObjectItem(root, key);
	if (!item) return 0;
	if (item->type == json_Number) return item->valueint;
	if (item->type == json_String && item->valuestring) return atoi(item->valuestring);
	return 0;
}

uint8_t cgi_geshihua_process_json(json_st *root)
{
	uint8_t ret = 0;
	uint8_t i = 0;
	char key[16];
	const char *param;
	sqlite3 *db = NULL;
	char *errmsg = NULL;
	char sql[256];

	ret = sqlite3_open("/mnt/usr/ss.db", &db);
	if (ret != SQLITE_OK) {
		printf("can not open the database %s\r\n", sqlite3_errmsg(db));
		sqlite3_close(db);
		return 0;
	}

	/* 更新 32 个摄像头 */
	for (i = 0; i < 32; i++) {
		sprintf(key, "stream%d", i + 1);
		param = json_get_str(root, key);
		if (!strlen(param)) {
			printf("param %s not found\r\n", key);
			continue;
		}
		if (verify_ip_address((char*)param)) {
			sprintf(key, "sel%d", i + 1);
			const char *sel = json_get_str(root, key);
			sprintf(sql, "update camera set address = \"%s\", url = \"/h264/ch%s/main/av_stream\" where id = %d",
				param, sel, i + 1);
			printf("  修改 ch %d sql: %s \r\n", i + 1, sql);
			ret = sqlite3_exec(db, sql, NULL, NULL, &errmsg);
			if (ret != SQLITE_OK)
				printf("更新失败，错误码:%d，错误原因:%s\r\n", ret, errmsg);
		}
	}

	/* left / right / stop */
	param = json_get_str(root, "left");
	if (verify_plc_ctrl((char*)param)) {
		sprintf(sql, "update plc_ctrl set cameras= \"%s\" where id = 1", param);
		sqlite3_exec(db, sql, NULL, NULL, &errmsg);
	}
	param = json_get_str(root, "right");
	if (verify_plc_ctrl((char*)param)) {
		sprintf(sql, "update plc_ctrl set cameras= \"%s\" where id = 2", param);
		sqlite3_exec(db, sql, NULL, NULL, &errmsg);
	}
	param = json_get_str(root, "stop");
	if (verify_plc_ctrl((char*)param)) {
		sprintf(sql, "update plc_ctrl set cameras= \"%s\" where id = 3", param);
		sqlite3_exec(db, sql, NULL, NULL, &errmsg);
	}

	/* controller: muxt4, dec, cam_passwd */
	{
		int muxt4_val = json_get_int(root, "muxt4");
		sprintf(sql, "update controller set muxt4_type= \"%d\" where id = 1", muxt4_val);
		sqlite3_exec(db, sql, NULL, NULL, &errmsg);
	}
	{
		int dec_val = json_get_int(root, "dec");
		sprintf(sql, "update controller set h_type= \"%d\" where id = 1", dec_val);
		sqlite3_exec(db, sql, NULL, NULL, &errmsg);
	}
	param = json_get_str(root, "cam_passwd");
	if (strlen(param)) {
		sprintf(sql, "update controller set passwd= \"%s\" where id = 1", param);
		sqlite3_exec(db, sql, NULL, NULL, &errmsg);
	}

	/* event: alarm_ip, alarm_port, event_type, hik_p, hik_t */
	param = json_get_str(root, "alarm_ip");
	if (verify_ip_address((char*)param)) {
		sprintf(sql, "update event set alarm_ip= \"%s\" where id = 1", param);
		sqlite3_exec(db, sql, NULL, NULL, &errmsg);
	}
	int port = json_get_int(root, "alarm_port");
	if (port > 100 && port < 20000) {
		sprintf(sql, "update event set alarm_port= \"%d\" where id = 1", port);
		sqlite3_exec(db, sql, NULL, NULL, &errmsg);
	}
	sprintf(sql, "update event set event_type= \"%d\" where id = 1", json_get_int(root, "event_type"));
	sqlite3_exec(db, sql, NULL, NULL, &errmsg);
	sprintf(sql, "update event set hik_p= \"%d\" where id = 1", json_get_int(root, "hik_p"));
	sqlite3_exec(db, sql, NULL, NULL, &errmsg);
	sprintf(sql, "update event set hik_t= \"%d\" where id = 1", json_get_int(root, "hik_t"));
	sqlite3_exec(db, sql, NULL, NULL, &errmsg);

	/* plc_info: plc_addr, plc_port, r0, r1, protocol */
	param = json_get_str(root, "plc_addr");
	if (verify_ip_address((char*)param)) {
		sprintf(sql, "update plc_info set address= \"%s\" where id = 1", param);
		sqlite3_exec(db, sql, NULL, NULL, &errmsg);
	}
	port = json_get_int(root, "plc_port");
	if (port > 200 && port < 20000) {
		sprintf(sql, "update plc_info set port= \"%d\" where id = 1", port);
		sqlite3_exec(db, sql, NULL, NULL, &errmsg);
	}
	int val = json_get_int(root, "r0");
	if (val < 50000) {
		sprintf(sql, "update plc_info set r0= \"%d\" where id = 1", val);
		sqlite3_exec(db, sql, NULL, NULL, &errmsg);
	}
	val = json_get_int(root, "r1");
	if (val < 50000) {
		sprintf(sql, "update plc_info set r1= \"%d\" where id = 1", val);
		sqlite3_exec(db, sql, NULL, NULL, &errmsg);
	}
	val = json_get_int(root, "protocol");
	if (val < 10) {
		sprintf(sql, "update plc_info set protocol= \"%d\" where id = 1", val);
		sqlite3_exec(db, sql, NULL, NULL, &errmsg);
	}

	sqlite3_close(db);
	return 1;
}

uint8_t set_scene_process_json(json_st *root)
{
	uint8_t ret = 0;
	uint8_t i = 0;
	char key[16];
	const char *param;
	sqlite3 *db = NULL;
	char *errmsg = NULL;
	char sql[256];

	ret = sqlite3_open("/mnt/usr/ss.db", &db);
	if (ret != SQLITE_OK) {
		printf("can not open the database %s\r\n", sqlite3_errmsg(db));
		sqlite3_close(db);
		return 0;
	}

	for (i = 4; i < 12; i++) {
		sprintf(key, "name%d", i);
		param = json_get_str(root, key);
		if (strlen(param)) {
			sprintf(sql, "update plc_ctrl set cmd= \"%s\" where id = %d", param, i);
			printf("  修改 cmd %d: %s \r\n", i, param);
			ret = sqlite3_exec(db, sql, NULL, NULL, &errmsg);
			if (ret != SQLITE_OK)
				printf("更新失败，错误码:%d，错误原因:%s\r\n", ret, errmsg);
		}

		sprintf(key, "cams%d", i);
		param = json_get_str(root, key);
		if (strlen(param) && verify_plc_ctrl((char*)param)) {
			sprintf(sql, "update plc_ctrl set cameras= \"%s\" where id = %d", param, i);
			printf("  修改 cams %d: %s \r\n", i, param);
			ret = sqlite3_exec(db, sql, NULL, NULL, &errmsg);
			if (ret != SQLITE_OK)
				printf("更新失败，错误码:%d，错误原因:%s\r\n", ret, errmsg);
		}
	}

	sqlite3_close(db);
	return 1;
}

void cgi_fileup_reboot(void)
{
	
}

/**
*@brief		在指定长度内查找子串（二进制安全）
*/
static uint8_t* mem_find(uint8_t *haystack, uint32_t haystack_len, const char *needle, uint32_t needle_len)
{
	uint32_t i;
	if(needle_len == 0 || needle_len > haystack_len) return NULL;
	for(i = 0; i <= haystack_len - needle_len; i++){
		if(memcmp(haystack + i, needle, needle_len) == 0)
			return haystack + i;
	}
	return NULL;
}

/**
*@brief		处理文件上传的第一包：解析multipart头，打开文件，写入首包正文
*@param		http_request：http请求结构体
*@param		len：首包数据总长度（已存在URI中）
*@return	1-成功开始上传  0-失败
*
* multipart 格式：
*   --boundary\r\n
*   Content-Disposition: form-data; name="file"; filename="xxx"\r\n
*   Content-Type: ...\r\n
*   \r\n
*   <文件正文>
*   \r\n--boundary--\r\n
*/
uint8_t cgi_fileup_process(http_request_t http_request, uint32_t len)
{
	char boundary[64] = {0};
	char filename[64] = {0};
	char filePath[128];
	char sub[16] = {0};
	uint32_t content_len, upload_file_len;
	uint8_t *pos0, *part_start, *body_start, *fn_start, *fn_end;
	char dash_boundary[70];		/* "--boundary" */

	pos0 = (uint8_t*)http_request->URI;

	/* 从HTTP头部解析 boundary 和 Content-Length */
	mid((char*)pos0, "boundary=", "\r\n", boundary);
	mid((char*)pos0, "Content-Length: ", "\r\n", sub);
	content_len = atoi(sub);
	printf("fileup: boundary=%s content_len=%d first_pkg=%d\r\n", boundary, content_len, len);

	if(strlen(boundary) == 0){
		printf("fileup: no boundary\r\n");
		return 0;
	}

	/* 构造 "--boundary"，这才是实际出现在正文里的分隔符 */
	snprintf(dash_boundary, sizeof(dash_boundary), "--%s", boundary);
	uint32_t db_len = strlen(dash_boundary);

	/* 在第一包里找 "--boundary"（只找一次，就是 part 的起始行） */
	part_start = mem_find(pos0, len, dash_boundary, db_len);
	if(part_start == NULL){
		printf("fileup: boundary not found in first pkg\r\n");
		return 0;
	}
	/* 跳过 "--boundary\r\n" */
	part_start += db_len;
	if(part_start[0] == '\r' && part_start[1] == '\n')
		part_start += 2;

	/* 从 part 头里提取 filename */
	fn_start = mem_find(part_start, len - (part_start - pos0), "filename=\"", 10);
	if(fn_start == NULL){
		printf("fileup: no filename\r\n");
		return 0;
	}
	fn_start += 10;
	fn_end = (uint8_t*)memchr(fn_start, '"', len - (fn_start - pos0));
	if(fn_end == NULL || (fn_end - fn_start) >= (int)sizeof(filename)){
		printf("fileup: filename too long or not closed\r\n");
		return 0;
	}
	memcpy(filename, fn_start, fn_end - fn_start);
	filename[fn_end - fn_start] = 0;
	printf("fileup: filename=%s\r\n", filename);

	/* 找 part 头部结束的 \r\n\r\n，之后就是文件正文 */
	body_start = mem_find(part_start, len - (part_start - pos0), "\r\n\r\n", 4);
	if(body_start == NULL){
		printf("fileup: part header not complete in first pkg\r\n");
		return 0;
	}
	body_start += 4;

	/* 文件大小 = content_len - (body_start 到 HTTP body 起点的偏移)
	 * HTTP body 起点 = \r\n\r\n 之后，即 HTTP 头部结束
	 * 尾部固定开销: \r\n--boundary--\r\n = 2 + 2 + db_len + 2 = db_len + 6 */
	uint8_t *http_body = mem_find(pos0, len, "\r\n\r\n", 4);
	if(http_body == NULL){ printf("fileup: no http header end\r\n"); return 0; }
	http_body += 4;

	uint32_t part_header_len = body_start - http_body;	/* multipart 头部长度（含 --boundary\r\n ... \r\n\r\n） */
	upload_file_len = content_len - part_header_len - (db_len + 6);
	printf("fileup: file_size=%d\r\n", upload_file_len);

	/* 打开目标文件 */
	sprintf(filePath, "update/%s", filename);
	FILE *fp = fopen(filePath, "wb+");
	if(fp == NULL){
		printf("fileup: open %s failed\r\n", filePath);
		return 0;
	}

	/* 写入首包中已经到达的文件正文字节 */
	uint32_t first_body_len = (pos0 + len) > body_start ? (uint32_t)(pos0 + len - body_start) : 0;
	if(first_body_len > upload_file_len)
		first_body_len = upload_file_len;	/* 超小文件单包完成 */

	if(first_body_len > 0)
		fwrite(body_start, 1, first_body_len, fp);
	printf("fileup: first write %d bytes\r\n", first_body_len);

	strcpy(http_request->fileup_name, filename);
	http_request->fileup_size    = upload_file_len;
	http_request->fileup_written = first_body_len;

	if(first_body_len >= upload_file_len){
		fclose(fp);
		http_request->fileup_fp = NULL;
		printf("fileup: done in single pkg\r\n");
		return 1;
	}

	/* 多包上传，后续包由 parse_http_request 直接写文件 */
	http_request->fileup_fp = fp;
	return 1;
}
void make_upok_response(uint16_t delay, char* url,char* cgi_response_buf)
{
  sprintf(cgi_response_buf,"<html><head><title>Function configuration</title><script language=javascript>j=%d;function func(){document.getElementById('delay').innerText=' '+j + ' ';j--;setTimeout('func()',1000);if(j==0)location.href='http://%d.%d.%d.%d/';}</script></head><body onload='func()'>upload firm success, new firm system will reboot in<span style='color:red;' id='delay'></span> seconds.</body></html>",delay,url[0],url[1],url[2],url[3]);
  return;
}
void make_uperror_response(uint16_t delay, char* url,char* cgi_response_buf)
{
  sprintf(cgi_response_buf,"<html><head><title>Function configuration</title><script language=javascript>j=%d;function func(){document.getElementById('delay').innerText=' '+j + ' ';j--;setTimeout('func()',1000);if(j==0)location.href='http://%d.%d.%d.%d/';}</script></head><body onload='func()'>Sorry, you upload wrong firmware, the module will reboot in<span style='color:red;' id='delay'></span> seconds.</body></html>",delay,url[0],url[1],url[2],url[3]);
  return;
}
//***************************************************************/


 /**
*@brief		  转化转义字符为ascii charater 
*@param		  url：需要转化网页地址
*@return	  无
*/
void unescape_http_url(char * url)
{
	int x, y;
	for (x = 0, y = 0; url[y]; ++x, ++y) 
	{
		if ((url[x] = url[y]) == '%') 
		{
			url[x] = c2d(url[y+1])*0x10+c2d(url[y+2]);
			y+=2;
		}
	}
	url[x] = '\0';
}

 /**
*@brief		  执行一个答复，如 html, gif, jpeg,etc.
*@param		  buf- 答复数据
*@param			type- 答复数据类型
*@param			len-  答复数据长度
*@return	  无
*/
void make_http_response_head(u_char* buf,uint8_t type,uint32_t len)
{
	char * head;
	char tmp[10];
	memset(buf,0x00,MAX_URI_SIZE); 
	/* 文件类型*/
	if 	(type == PTYPE_HTML) head = RES_HTMLHEAD_OK;
	else if (type == PTYPE_GIF)	  head = RES_GIFHEAD_OK;
	else if (type == PTYPE_TEXT)	head = RES_TEXTHEAD_OK;
	else if (type == PTYPE_JPEG)	head = RES_JPEGHEAD_OK;
	else if (type == PTYPE_FLASH)	head = RES_FLASHHEAD_OK;
	else if (type == PTYPE_MPEG)	head = RES_MPEGHEAD_OK;
	else if (type == PTYPE_PDF)	  head = RES_PDFHEAD_OK;
	else if (type == PTYPE_SCRIPT)	  head =RES_SCRIPTHEAD_OK	;
	sprintf(tmp,"%d", len);	
	strcpy((char*)buf, head);
	strcat((char*)buf, tmp);
	strcat((char*)buf, "\r\n\r\n");
}

 /**
*@brief		  解析每一个http响应
*@param		  request： 新格式体，http发送的原始数据组
*@return	  无，strtok针对纯文本有效，处理bin不能使用新格式体
*/
int parse_http_request(http_request_t  request,u_char * buf,uint32_t len)
{
	char * nexttok=NULL;
	char tmp_buf[128];
	u_char *tail;

	/* 文件上传中：直接写文件，不存URI */
	if(request->fileup_fp != NULL){
		request->pkgLen += len;
		uint32_t remaining = request->fileup_size - request->fileup_written;
		if(len >= remaining){
			/* 最后一包，只写文件正文部分（去掉尾部boundary） */
			fwrite(buf, 1, remaining, request->fileup_fp);
			request->fileup_written += remaining;
			fclose(request->fileup_fp);
			request->fileup_fp = NULL;
			printf("fileup done: %s, size=%d\r\n", request->fileup_name, request->fileup_written);
			return 0;
		}else{
			fwrite(buf, 1, len, request->fileup_fp);
			request->fileup_written += len;
			if((request->fileup_written % (512*1024)) < len)
				printf("fileup: %d / %d\r\n", request->fileup_written, request->fileup_size);
			return 1;
		}
	}

	if(request->headLen == 0){
		
		if(!strncmp((char*)buf, "GET",3) ||!strncmp((char*)buf, "get",3) )
		{
			request->METHOD = METHOD_GET;
			nexttok = (char*)buf+4;			
		}
		else if (!strncmp((char*)buf, "HEAD",4) || !strncmp((char*)buf,"head",4))	
		{
			request->METHOD = METHOD_HEAD;
			nexttok = (char*)buf+5;  		
		}
		else if (!strncmp((char*)buf, "POST",4) || !strncmp((char*)buf,"post",4))
		{
			request->METHOD = METHOD_POST;
			nexttok = (char*)buf+5;
		}
		else
		{
			request->METHOD = METHOD_ERR;
		}

		if(!nexttok)
		{
			request->METHOD = METHOD_ERR; 			
			return 0;
		}
		tail = str_nstr(buf,"\r\n\r\n",len);
		if(tail){
			request->headLen = tail-buf+4;
		}
		mid((char*)buf,"Content-Length: ","\r\n",tmp_buf);
		if(strlen(tmp_buf)){
			request->contentLen=atoi(tmp_buf);
		}
		printf(">>>>>>>contentLen=%d:%d\r\n",request->contentLen,request->headLen);
		if(len <= MAX_URI_SIZE)
			memcpy(request->URI,buf,len);
		else
			memcpy(request->URI,buf,MAX_URI_SIZE);
	}

	request->pkgLen+=len;

	if(request->METHOD==METHOD_GET)
		return 0;	
	printf(">>>>>>>con=%d:%d:%d\r\n",request->contentLen,request->headLen,request->pkgLen);
	if(request->METHOD==METHOD_POST && request->pkgLen >= request->headLen+request->contentLen){
		if(request->pkgLen > len) {
			uint32_t offset = request->pkgLen - len;
			if(offset + len <= MAX_URI_SIZE) {
				memcpy(request->URI + offset, buf, len);
			}
		}
		printf(">>>length is right \r\n");
		return 0;
	}
	/* 中间包 */
	if(request->pkgLen > len) {
		uint32_t offset = request->pkgLen - len;
		if(offset + len <= MAX_URI_SIZE) {
			memcpy(request->URI + offset, buf, len);
		}
	}
	return 1;
}

 /**
*@brief		  得到响应过程中的下一个参数
*@param		  url：需要转化网页地址
*@param			param_name： 
*@return	  返回一个数据url中某参数名的=号之后的参数
*/
uint8_t* get_http_param_value(char* uri, char* param_name)
{
	uint16_t len;
	uint8_t* pos2;
	uint8_t* name=0; 
	uint8_t *ret=pub_buf;
	uint16_t content_len=0;
	char tmp_buf[10]={0x00,};
	if(!uri || !param_name)
		return 0;
	/***************/
	mid(uri,"Content-Length: ","\r\n",tmp_buf);
	content_len=atoi16(tmp_buf,10);
	uri = (char*)strstr(uri,"\r\n\r\n");
	uri+=4;
	//printf("uri=%s\r\n",uri);//ip=172.16.10.245&sub=255.255.255.0&gw=172.16.10.1
	uri[content_len]=0;
	/***************/	 
	name= (uint8_t *)str_nstr((u_char*)uri,param_name,4096);
	if(name)
	{
		name += strlen(param_name) + 1; 
		pos2=(uint8_t*)strstr((char*)name,"&");
		if(!pos2) 
		{
			pos2=name+strlen((char*)name);
		}
		len=0;
		len = pos2-name;
		if(len)
		{
			ret[len]=0;
			strncpy((char*)ret,(char*)name,len);
			unescape_http_url((char *)ret);
			replacetochar((char *)ret,'+',' ');
		}
		else
			ret[0]=0;
	}
	else
		return 0;
	return ret;		
}
/**
*@brief		通用静态文件响应：响应头+首批数据填writeBuf，大文件保留fp给write handler分次读取
*@param		c: 连接
*@param		http_response: 临时缓冲区(tx_buf)
*@param		h_file: 文件路径
*@param		type: PTYPE_HTML / PTYPE_SCRIPT 等
*@return	1=数据已缓存等write事件发送  0=404已直接发送
*/
static int static_file_respond(conn_t c, u_char* http_response, char *h_file, uint8_t type)
{
	http_request_t req = (http_request_t)c->data;
	buf_t wb = &req->writeBuf;
	uint32_t file_len, first_read;

	printf("try to open %s\r\n", h_file);
	FILE *fp = fopen(h_file, "r");
	if(fp == NULL){
		printf("can not open %s\r\n", h_file);
		memcpy(http_response, ERROR_HTML_PAGE, sizeof(ERROR_HTML_PAGE));
		c->send(c, (uint8_t *)http_response, strlen((char const*)http_response));
		return 0;
	}

	/* 获取文件总大小 */
	fseek(fp, 0, SEEK_END);
	file_len = ftell(fp);
	fseek(fp, 0, SEEK_SET);
	printf("file len %d \r\n", file_len);

	/* 响应头写入 writeBuf */
	make_http_response_head(http_response, type, file_len);
	buf_append(wb, http_response, strlen((char const*)http_response));

	/* 首批文件数据填满 writeBuf 剩余空间 */
	uint32_t space = wb->capacity - wb->size - 64; /* 留点余量 */
	first_read = (file_len < space) ? file_len : space;
	buf_extend(wb, first_read);
	first_read = fread(wb->tail, 1, first_read, fp);
	wb->tail += first_read;
	wb->size += first_read;

	if(first_read >= file_len){
		/* 小文件一次读完，不需要保留 fp */
		fclose(fp);
		req->send_fp = NULL;
		req->send_remain = 0;
	} else {
		/* 大文件，保留 fp 和剩余长度，write handler 后续分次读取 */
		req->send_fp = fp;
		req->send_remain = file_len - first_read;
	}

	add_event(c->write, WRITE_EVENT);
	return 1;
}

/**
*@brief		接收http请求报文并发送http响应
*@param		s: http服务器socket
*@param		buf：解析报文内容
*@return	无
*/
//返回0表示解析成功了
int proc_http(conn_t c, uint8_t * buf,uint32_t len)
{
	char* name,*head; 											
	char req_name[128]={0x00,};							
	uint8_t* http_response;					/*定义一个http响应报文的指针*/
	int res =0;
	int buffered = 0;						/*1=响应已缓存到writeBuf，等write事件发送*/
	http_request_t http_request;			/*定义http请求报文头的结构体指针*/
	http_response = ((http_request_t)c->data)->tx_buf;
	http_request = (http_request_t)c->data;
	res = parse_http_request(http_request, buf,len);    		/*解析http请求报文头*/
	mid(http_request->URI, "/", " ", req_name);		/*获取该请求的文件名*/
	if(res==1&&strcmp(req_name,"fileup.cgi")!=0) return 1;
	static char tx_buf[4096];
				
	switch (http_request->METHOD)		
	{
		case METHOD_ERR :																			/*请求报文头错误*/
			memcpy(http_response, ERROR_REQUEST_PAGE, sizeof(ERROR_REQUEST_PAGE));
			c->send(c, (uint8_t *)http_response, strlen((char const*)http_response));
			break;		
		case METHOD_HEAD:																			/*HEAD请求方式*/
		case METHOD_GET:																			/*GET请求方式*/
			head = (char*)str_nstr((u_char*)http_request->URI,(char*)" ",128);
			if(head){
				name = (char*)str_nstr((u_char*)head+1,(char*)" ",128);
				if(name){
					memcpy(req_name,head+1,name-head-1);
				}
			}
			name = req_name;
			printf("get %s \r\n",name);
			if(strcmp(name,"/index.htm")==0 || strcmp(name,"/")==0 || (strcmp(name,"/index.html")==0))
			{
				buffered = static_file_respond(c,http_response,INDEX_HTML,PTYPE_HTML);
			}
			else if(strcmp(name,"/api/config")==0)
			{
				make_post_config_json(tx_buf,json_config);
				sprintf((char *)http_response,"%s%d\r\n\r\n%s",RES_JSONHEAD_OK,(int)strlen(tx_buf),tx_buf);
				printf(">>>%s\r\n",http_response);
				c->send(c, (uint8_t *)http_response, strlen((char const*)http_response));
			}
			else if(strcmp(name,"/api/scene")==0)
			{
				make_get_scene_json(tx_buf,json_config);
				sprintf((char *)http_response,"%s%d\r\n\r\n%s",RES_JSONHEAD_OK,(int)strlen(tx_buf),tx_buf);
				c->send(c, (uint8_t *)http_response, strlen((char const*)http_response));
			}
			else if(strcmp(name,"/scene")==0)
			{
				buffered = static_file_respond(c,http_response,SCENE_HTML,PTYPE_HTML);
			}
			else if(strcmp(name,"/js/axios.min.js")==0)
			{
				buffered = static_file_respond(c,http_response,"htdocs/js/axios.min.js",PTYPE_SCRIPT);
			}
			else if(strcmp(name,"/js/vue.min.js")==0)
			{
				buffered = static_file_respond(c,http_response,"htdocs/js/vue.min.js",PTYPE_SCRIPT);
			}
			else
			{
				memcpy(http_response, ERROR_HTML_PAGE, sizeof(ERROR_HTML_PAGE));//404
				c->send(c, (uint8_t *)http_response, strlen((char const*)http_response));
			}
			break;

		case METHOD_POST:									/*POST请求*/
			mid(http_request->URI, "/", " ", req_name);		/*获取该请求的文件名*/
			printf("post /%s \r\n",req_name);
			if(strcmp(req_name,"reboot.cgi")==0)			//post文件体				  	
			{
				sprintf(tx_buf,"{\"code\":0,\"msg\":\"rebooting\"}");
				sprintf((char *)http_response,"%s%d\r\n\r\n%s",RES_JSONHEAD_OK,(int)strlen(tx_buf),tx_buf);
				c->send(c, (uint8_t *)http_response, strlen((char *)http_response));
				printf("reboot......\r\n");
				system("reboot");
			}
			else if(strcmp(req_name,"saveConfig.cgi")==0)			  	//root
			{
				jsonContext_t ctx = NULL;
				json_st *json = parse_json_body(http_request, &ctx);
				if(json) {
					char temp = cgi_geshihua_process_json(json);
					if(temp)
						sprintf(tx_buf,"{\"code\":0,\"msg\":\"format success!\"}");
					else
						sprintf(tx_buf,"{\"code\":-1,\"msg\":\"format fail!\"}");
				} else {
					sprintf(tx_buf,"{\"code\":-1,\"msg\":\"invalid json\"}");
				}
				if(ctx) destroy_pool(ctx->pool);
				sprintf((char *)http_response,"%s%d\r\n\r\n%s",RES_JSONHEAD_OK,(int)strlen(tx_buf),tx_buf);
				c->send(c, (uint8_t *)http_response, strlen((char *)http_response));
			}
			else if(strcmp(req_name,"setScene.cgi")==0)			//post文件体				  	
			{
				jsonContext_t ctx = NULL;
				json_st *json = parse_json_body(http_request, &ctx);
				if(json) {
					char temp = set_scene_process_json(json);
					if(temp)
						sprintf(tx_buf,"{\"code\":0,\"msg\":\"set scene success!\"}");
					else
						sprintf(tx_buf,"{\"code\":-1,\"msg\":\"format fail!\"}");
				} else {
					sprintf(tx_buf,"{\"code\":-1,\"msg\":\"invalid json\"}");
				}
				if(ctx) destroy_pool(ctx->pool);
				sprintf((char *)http_response,"%s%d\r\n\r\n%s",RES_JSONHEAD_OK,(int)strlen(tx_buf),tx_buf);
				c->send(c, (uint8_t *)http_response, strlen((char *)http_response));
			}
			else if(strcmp(req_name,"login.cgi")==0)			//post文件体				  	
			{
				jsonContext_t ctx = NULL;
				json_st *json = parse_json_body(http_request, &ctx);
				const char *pwd = "";
				if(json) {
					pwd = json_get_str(json, "password");
				}
				if(strcmp(pwd,"123")==0)
				{
					sprintf(tx_buf,"{\"code\":0}");
					login_flag = 1;
				}else
				{
					sprintf(tx_buf,"{\"code\":1,\"msg\":\"password error\"}");
				}
				if(ctx) destroy_pool(ctx->pool);
				sprintf((char *)http_response,"%s%d\r\n\r\n%s",RES_JSONHEAD_OK,(int)strlen(tx_buf),tx_buf);
				c->send(c, (uint8_t *)http_response, strlen((char *)http_response));
			}
			else if(strcmp(req_name,"fileup.cgi")==0&&login_flag)			//post文件体			root	  	
			{
				if(http_request->fileup_fp != NULL){
					/* 上传进行中，parse_http_request已经写了文件，返回1等后续数据 */
					return 1;
				}else if(http_request->fileup_written > 0){
					/* 文件上传已完成（由parse_http_request关闭的文件） */
					printf("fileup complete: %s %d bytes\r\n", http_request->fileup_name, http_request->fileup_written);
					make_upok_response(15,(char*)json_config.localIp,tx_buf);
					sprintf((char *)http_response,"%s%d\r\n\r\n%s",RES_HTMLHEAD_OK,(int)strlen(tx_buf),tx_buf);
					c->send(c, (uint8_t *)http_response, strlen((char *)http_response));
					http_request->fileup_written = 0;
					http_request->fileup_size = 0;
					cgi_fileup_reboot();
				}else{
					/* 等 multipart part 头完整到达：URI 里必须能找到
					 * "--boundary" 之后的 "\r\n\r\n"（part 头结束标志）*/
					char boundary_buf[64] = {0};
					char dash_bnd[70] = {0};
					mid(http_request->URI, "boundary=", "\r\n", boundary_buf);
					snprintf(dash_bnd, sizeof(dash_bnd), "--%s", boundary_buf);
					uint8_t *part_hdr = mem_find((uint8_t*)http_request->URI,
					                             http_request->pkgLen,
					                             dash_bnd, strlen(dash_bnd));
					if(part_hdr == NULL){
						/* part 头还没到，继续等后续包 */
						return 1;
					}
					uint8_t *part_body = mem_find(part_hdr,
					                              http_request->pkgLen - (part_hdr - (uint8_t*)http_request->URI),
					                              "\r\n\r\n", 4);
					if(part_body == NULL){
						/* part 头还不完整，继续等 */
						return 1;
					}

					/* multipart 头已完整，开始解析并上传 */
					char temp;
					temp = cgi_fileup_process(http_request, http_request->pkgLen);
					if(!temp){
						make_uperror_response(3,(char*)json_config.localIp,tx_buf);
						sprintf((char *)http_response,"%s%d\r\n\r\n%s",RES_HTMLHEAD_OK,(int)strlen(tx_buf),tx_buf);
						c->send(c, (uint8_t *)http_response, strlen((char *)http_response));
					}else if(http_request->fileup_fp != NULL){
						/* 上传进行中，返回1等后续数据 */
						return 1;
					}else{
						/* 单包上传完成 */
						make_upok_response(15,(char*)json_config.localIp,tx_buf);
						sprintf((char *)http_response,"%s%d\r\n\r\n%s",RES_HTMLHEAD_OK,(int)strlen(tx_buf),tx_buf);
						c->send(c, (uint8_t *)http_response, strlen((char *)http_response));
						cgi_fileup_reboot();
					}
				}
			}
			break;
			
		default :
			break;
	}
	return buffered;
}

