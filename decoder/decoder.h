#ifndef _DECODER_H
#define _DECODER_H

#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <pthread.h>

#include "common.h"
#include "dec_buf.h"
#include "vdec.h"
#include "mpi_vo.h"
#include "parasePPS.h"

#define data_abs(a,b) ((a>=b)?(a-b):(b-a))
typedef struct decoder_st *decoder_t;
typedef struct rtpPkg_st  *rtpPkg_t;
typedef struct rtspChnStatus_st *rtspChnStatus_t;
typedef struct decEnv_st *decEnv_t; 


#define FILE_RECORD_EN 
#undef  FILE_RECORD_EN
typedef enum{PKG_BAD=-1,PKG_MIN=0,PKG_TXT=1} PKG_TYPE;

#define  VDEC_CHN_NUM_25 (25)
#define  VDEC_CHN_NUM_16 (16)
#define  VDEC_CHN_NUM_4 (4)


#define CHNS (VDEC_CHN_NUM_16)

/* 当前 VDEC 通道实际能撑住的参考帧数。
 * 受两处配置约束，改了那两处这里要同步改：
 *   vdec.c   u32RefFrameNum = 2
 *   hisidec.c fb_cnt = 3  ->  1 参考帧 + 1 当前解码帧 + 1 显示在途帧
 * 码流的 max_num_ref_frames 超过这个值，解码几帧后会因拿不到空闲 VB 块而卡死。 */
#define VDEC_SUPPORTED_REF_FRAMES  (1)


extern decEnv_t  decEnv;
struct decoder_st{
	int 	id;
	unsigned int timestamp;
	unsigned long long time40ms;
	unsigned short last_seqc;
	VDEC_STREAM_S decStream;
	dec_buf_t 	buf;
	//rtpPkg_t   rtpPkgList;
	pthread_mutex_t decLock;

	int slice_I_counter;
	int slice_P_counter;
	HEVCPPS_t hevcPPS;
	H264SPS_t h264SPS;				//最近一次解析到的H.264 SPS参数
	u_char *rbsp_buf;				//PPS解析用的RBSP缓冲区，避免频繁malloc
	unsigned char au_flags;			//当前正在组装的这一帧里出现过哪些NAL，见stream.h的AU_HAS_*
	unsigned FUA_STARTED:1;			//BUFER 是否接收到了  包头
	unsigned err:1;  				//表示当前画面为无视频状态，当有视频流来的时候，应该清除该标志
	unsigned startRcv:1;			//表示开始接收码流
	unsigned refused:1;				//表示此时不接受视频
	unsigned waitIfream:1;			//为1表示解码器没有参考帧，必须等到I帧才能继续送流
};


struct rtpPkg_st
{
	char magic[8];
	int cmd;
	int len;
	u_char data[1600];
};

struct rtspChnStatus_st{ //和RTSPclient通信的接口，当不是RTSP数据包的时候就会出现这个包
	int id;
	int err;
	int update; //表示该通道切换了视频源，可以进行reset操作
	int subwin;
};


struct decEnv_st{
	decoder_t dec25;
};

decEnv_t create_dec_chns(void);

void free_dec_chns(decEnv_t);

#endif
