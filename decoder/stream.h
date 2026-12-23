#ifndef _STREAM_H
#define _STREAM_H


#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <sys/types.h>
#include "buf.h"
#include "decoder.h"

int process_rtp(u_char *bufIN, size_t inLen,int chn, decoder_t,int);
int UnpackRTPH264( u_char *bufIN, size_t len, decoder_t);
int UnpackRTPH265( u_char *bufIN, size_t len, decoder_t);
int make_seqc_right(u_char *bufIN, size_t len, int chn ,decoder_t dec);

#define RTP_PPS 		(0x00000001)
#define RTP_SPS 		(0x00000002)
#define RTP_I			(0x00000004)
#define RTP_P			(0x00000008)
#define RTP_PKG			(0x00000020)
#define RTP_VPS			(0x00000040)

#define RTP_ERR         (0x00000010)

/* dec->au_flags：记录当前正在组装的一帧(AU)里出现过哪些NAL，
 * au_flush 据此判断这一帧能不能送进解码器 */
#define AU_HAS_IDR		(0x01)	//H264 IDR(5) / H265 BLA~CRA(16~21)，不依赖参考帧，可独立解码
#define AU_HAS_PARAM	(0x02)	//SPS/PPS/VPS 参数集
#define AU_HAS_SLICE	(0x04)	//含有图像数据的 slice
#define AU_BAD			(0x08)	//这一帧超出了 dec_buf 容量，已被截断

#endif
