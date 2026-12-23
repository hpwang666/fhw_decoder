#include "stream.h"
#include "decoder.h"
#include "common.h"
#include <time.h>

#include "parasePPS.h"

#ifdef FILE_RECORD_EN
	extern FILE *fp;
	int fileCnt=0;
#endif


static void au_flush(decoder_t dec, int chn);

/* 收到 SPS 时解析出码流对解码器的资源要求。
 * SPS 每个 IDR 都会重发（1 秒一次），所以只在内容变化时打印，避免刷屏。 */
static void check_h264_sps(decoder_t dec, u_char *nal, int len)
{
	struct H264SPS_st now;

	if (parase_h264_sps(nal, len, dec->rbsp_buf, &now) != 0) {
		printf("chn%d: SPS parse failed (len=%d)\r\n", dec->id, len);
		return;
	}

	if (dec->h264SPS->valid &&
	    dec->h264SPS->max_num_ref_frames == now.max_num_ref_frames &&
	    dec->h264SPS->coded_width        == now.coded_width &&
	    dec->h264SPS->coded_height       == now.coded_height &&
	    dec->h264SPS->profile_idc        == now.profile_idc)
		return;									/* 和上次一样，不重复打印 */

	*dec->h264SPS = now;

	printf("chn%d SPS: profile=%u level=%u %ux%u (coded %ux%u) "
	       "ref_frames=%u poc_type=%u gaps=%u\r\n",
	       dec->id, now.profile_idc, now.level_idc,
	       now.width, now.height, now.coded_width, now.coded_height,
	       now.max_num_ref_frames, now.pic_order_cnt_type,
	       now.gaps_in_frame_num_allowed_flag);

	if (now.max_num_ref_frames > VDEC_SUPPORTED_REF_FRAMES) {
		printf("\033[0;31mchn%d: max_num_ref_frames=%u 超过本机能力 %d",dec->id, now.max_num_ref_frames, VDEC_SUPPORTED_REF_FRAMES);
		// 一般摄像头设置为1  超过后拿不到空闲 VB 块而卡死。
		//  请编码端设 ref=1，或同步加大 hisidec.c 的 fb_cnt 
		//  和 vdec.c 的 u32RefFrameNum ,但这个需要大量的内存
		fflush(stdout);
	}
}
/* 丢掉正在组装的半帧，并要求下一帧必须是I帧 */
static void au_drop(decoder_t dec)
{
	dec_buf_init(dec->buf);
	dec->au_flags    = 0;
	dec->FUA_STARTED = 0;
	dec->waitIfream  = 1;
}

/* 往当前AU追加数据。dec_buf放不下时会把缓存清空并返回1，
 * 这种帧已经残缺，标记 AU_BAD，au_flush 里直接丢掉 */
static void au_append(decoder_t dec, const void *data, size_t n)
{
	if (dec_buf_append(dec->buf, data, n))
		dec->au_flags |= AU_BAD;
}

/* 按NAL类型记录当前AU的内容 */
static void h264_au_mark(decoder_t dec, u_char nalType)
{
	switch (nalType) {
		case 5:  dec->au_flags |= AU_HAS_IDR | AU_HAS_SLICE; break;	//IDR
		case 1:  dec->au_flags |= AU_HAS_SLICE; break;				//非IDR slice(P/B)
		case 7:														//SPS
		case 8:  dec->au_flags |= AU_HAS_PARAM; break;				//PPS
		default: break;
	}
}

static void h265_au_mark(decoder_t dec, u_char nalType)
{
	if (nalType >= 16 && nalType <= 21)			//BLA/IDR/CRA，可独立解码
		dec->au_flags |= AU_HAS_IDR | AU_HAS_SLICE;
	else if (nalType <= 9)						//TRAIL/TSA/STSA/RADL/RASL
		dec->au_flags |= AU_HAS_SLICE;
	else if (nalType >= 32 && nalType <= 34)	//VPS/SPS/PPS
		dec->au_flags |= AU_HAS_PARAM;
}

int process_rtp(u_char *bufIN, size_t inLen, int chn,decoder_t dec,int dec_type)
{
	int rtpType;	
	int newFrame=0;
	newFrame =make_seqc_right( bufIN, inLen,  chn,dec);	//丢包统计要一直做，否则恢复时会刷屏报错

	if(dec->refused){
		//此时不送解码，半帧留着没用；恢复后解码器已经没有参考帧，必须重新等I帧
		au_drop(dec);
		return 0;
	}

	if(dec_type==1)
		rtpType = UnpackRTPH265(bufIN,inLen,dec);
	else 
		rtpType = UnpackRTPH264(bufIN,inLen,dec);
	rtpType=rtpType;
	if(newFrame)
		au_flush(dec,chn);
	return 0;
}

#define DEC_TIMESTAMP  (dec->time40ms)




/* 把缓冲里的一整帧送给解码器 */
static void au_flush(decoder_t dec, int chn)
{
	int ret;
	unsigned char f = dec->au_flags;
	int keyAu;			//关键帧，不依赖参考帧，可以直接送
	int paramOnly;		//只有参数集没有图像数据，送下去不会产生画面

	if (dec->buf->size == 0) return;
#ifdef FILE_RECORD_EN
	if(fileCnt>60){
		if(fp){
			printf("close\r\n");
			fclose(fp);
		}
		fp=NULL;
	}
	else{
		fwrite(dec->buf->head,1,dec->buf->size,fp);
		fflush(fp);
	}
	fileCnt++;

#endif

	keyAu     = (f & AU_HAS_IDR) != 0;
	paramOnly = (f & AU_HAS_PARAM) && !(f & AU_HAS_SLICE);

	//必须保证重新开始解码之前先解一个I帧，否则P/B帧找不到参考帧，画面就是绿屏/花屏
	if (f & AU_BAD) {
		//帧被dec_buf截断，送下去一样是花屏
		printf("%d: au truncated (dec_buf too small), dropped, wait for I frame\r\n", chn);
		dec->waitIfream = 1;
	}
	else if (dec->refused) {
		dec->waitIfream = 1;
	}
	else if (dec->waitIfream && !keyAu && !paramOnly) {
		printf("chn: %d waiting for I frame so frame P/B droped\r\n",chn);
	}
	else {
		dec->decStream.u64PTS =DEC_TIMESTAMP;//由VO模块进行帧率控制
		dec->decStream.pu8Addr = dec->buf->head;
		dec->decStream.u32Len  = dec->buf->size;
		dec->decStream.bEndOfFrame  = FY_TRUE;
		dec->decStream.bEndOfStream = FY_FALSE;

		ret=FY_MPI_VDEC_SendStream(chn, &(dec->decStream), 0);
		if(ret !=FY_SUCCESS) printf("%d:may be dec is busy: %x\r\n",chn,ret);
		//I帧确实进了解码器才解除等待，发送失败的话后面的P帧依旧没有参考帧
		else if (dec->waitIfream && keyAu) {
			printf("%d: I frame sent, resume decoding\r\n", chn);
			dec->waitIfream = 0;
		}
	}

	dec_buf_init(dec->buf);
	dec->au_flags = 0;
	dec->FUA_STARTED = 0;
}
/*
   The FU indicator octet has the following format:

      +---------------+
      |0|1|2|3|4|5|6|7|
      +-+-+-+-+-+-+-+-+
      |F|NRI|  Type   |
      +---------------+

   The FU header has the following format:

      +---------------+
      |0|1|2|3|4|5|6|7|
      +-+-+-+-+-+-+-+-+
      |S|E|R|  Type   |
      +---------------+
*/	  
#define RTP_HEADLEN 16
static const u_char startCode[4]={0x00,0x00,0x00,0x01};
int UnpackRTPH264( u_char *bufIN, size_t len, decoder_t dec)
{
	if (len < RTP_HEADLEN) return -1 ;


	
	//static time_t now,old;
	u_char * src = bufIN + RTP_HEADLEN;
	u_char head1 = * src; // 获取第一个字节
	u_char head2 = * (src + 1); // 获取第二个字节
	u_char nal = head1 & 0x1f ; // 获取FU indicator的类型域，
	u_char flag = head2 & 0xe0 ; // 获取FU header的前三位，判断当前是分包的开始、中间或结束
	u_char nal_fua = (head1 & 0xe0 ) | (head2 & 0x1f ); // FU_A nal  海康的只有I帧  和  P帧
	
	int bFinishFrame = 0 ;

	//printf("%x \r\n",nal);
	//fflush(stdout);
	if (nal == 0x1c ){  // 判断NAL的类型为0x1c=28，说明是FU-A分片
		if (flag == 0x80 ){ // 开始
			// pBufTmp = src - 3 ;
			// *(( int * )(  pBufTmp)) = 0x01000000 ;  
			* (( u_char * )(src) + 1 ) = nal_fua;


			au_append(dec, startCode, 4) ; 
			au_append(dec,src+1,len - RTP_HEADLEN-1);
			
			//printf(">>%x\n",nal_fua);
			//+---------------+
			//|0|1|2|3|4|5|6|7|
			//+-+-+-+-+-+-+-+-+
			//|F|NRI| Type    |
			//+---------------+
			//00 00 00 01 67    (SPS)
			//00 00 00 01 68    (PPS)
			//00 00 00 01 65    ( IDR 帧)
			//00 00 00 01 61    (P帧)
			//00 00 00 01 41    (P帧) 只是重要级别NRI和61不一样
			//正常的是应该只读Type来判断帧类型，此处和NRI合为一体了
			//outLen = len - RTP_HEADLEN + 3 ;
			dec->FUA_STARTED =1;
			//printf("%x:%d \n",flag,seqc);
		}
		else if (flag == 0x40){ // 结束
			// pBufTmp = src + 2 ;
			// outLen = len - RTP_HEADLEN - 2 ;
			au_append(dec,src+2,len - RTP_HEADLEN-2);
			h264_au_mark(dec, nal_fua & 0x1f);
			if((nal_fua&0x1f) == 0x05) bFinishFrame =RTP_I;
			else  bFinishFrame = RTP_P;
			if(dec->FUA_STARTED == 0){
				//丢了分片首包，这一帧已经残缺，重新等I帧
				bFinishFrame=0;
				au_drop(dec);
				printf("bad buf \n");
				return bFinishFrame;
			} 
		}
		else{ // 中间
			au_append(dec,src+2,len - RTP_HEADLEN-2);
		}
		//au_append(dec,pBufTmp,outLen);
	}
	else if(nal == 0x18){//STAP-A：一个 RTP 包里有多个 NAL，每个前面 2 字节长度
		size_t remain = len - RTP_HEADLEN - 1;
		u_char *p = src+1;
		while (remain > 2) {
			size_t n = ((size_t)p[0] << 8) | p[1];
			p += 2; remain -= 2;
			if (n == 0 || n > remain) break;
			//if ((p[0] & 0x1f) == 7) check_h264_sps(dec, p, (int)n);
			au_append(dec, startCode, 4) ; 
			au_append(dec,p,n);
			h264_au_mark(dec, p[0] & 0x1f);
			//printf("n=%d remain=%d\r\n",n,remain);
			//printf("STAP-A nal type:%d\r\n",p[0] & 0x1f);
			p += n; remain -= n;
		}
		bFinishFrame=RTP_PKG;//单包数据
	}
	else /*if(nal <=23 && nal >=1)*/ { // 单包数据  // 所有的包都会拆包，除了 NALU 7,8,6 序列结束，码流结束，分界符
		
		au_append(dec, startCode, 4) ; 
		au_append(dec,src,len - RTP_HEADLEN);
		h264_au_mark(dec, nal);

		switch(nal){
			case 7: // sequence parameter set (SPS)
				//check_h264_sps(dec, src, (int)(len - RTP_HEADLEN));
				bFinishFrame=RTP_PKG;//单包数据
				break;
			case 1: //signel pkg
			case 8: // picture parameter set (PPS)
				bFinishFrame=RTP_PKG;//单包数据
				break;
			default: 
				bFinishFrame=RTP_PKG;//单包数据
		}
	}
	return bFinishFrame;
}


int UnpackRTPH265( u_char *bufIN, size_t len, decoder_t dec)
{
	
	if (len < RTP_HEADLEN+1) {
		printf("len is too small \r\n");

		return 0;
	}
	
	u_char * src = bufIN + RTP_HEADLEN;
	u_char head1 = * src; // 获取第一个字节
	u_char head2 = * (src + 2); // 获取第3个字节
	u_char nal = ((head1>>1) & 0x3f)	; // 
	u_char flag = head2  ; // 获取FU header的前三位，判断当前是分包的开始、中间或结束
	u_char nal_fua =  (head2 & 0x3f ); // FU_A nal  海康的只有I帧  和  P帧

	

	u_char nalu_header0 = (u_char) (nal_fua<<1)|(*src &0x81);
	u_char nalu_header1 = *(src+1);	  
	int bFinishFrame = 0 ;

	//printf("%x %x %02x\r\n",nal,nal_fua,head2>>3);

	
	if (nal == 48) printf("this is 48\r\n");
	if (nal == 49 ){  // 判断NAL的类型为0x1c=28，说明是FU-A分片
		if (flag & 0x80 ){ // 开始
			
			* (( u_char * )( src) + 1 ) = nalu_header0;
			* (( u_char * )( src) + 2 ) = nalu_header1;

			au_append(dec, startCode, 4) ; 
			au_append(dec,src+1,len - RTP_HEADLEN-1);

			dec->FUA_STARTED =1;
		}
		else if (flag & 0x40){ // 结束
			if(nal_fua == 0x13){//||nal_fua == 0x02  0x02完全是为了单独适配吊具
				bFinishFrame =RTP_I;
				//printf("RTP_I \n");
				if(dec->hevcPPS->tiles_enabled_flag)
					dec->slice_I_counter++;
			} 
			else  if(nal_fua == 0x01){
				bFinishFrame = RTP_P;
				//printf("RTP_P \n");
				if(dec->hevcPPS->tiles_enabled_flag)
					dec->slice_P_counter++;
			}
			if(dec->FUA_STARTED == 0){
				//丢了分片首包，这一帧已经残缺，重新等I帧
				bFinishFrame=0;
				au_drop(dec);
				printf("bad buf \n");
				return bFinishFrame;
			} 
			h265_au_mark(dec, nal_fua);
			au_append(dec,  src + 3, len - RTP_HEADLEN - 3) ; 
		}
		else{ // 中间
			au_append(dec,  src + 3, len - RTP_HEADLEN - 3) ; 
		}
	}
	else  { // 单包数据  
		//printf("nal == %d\r\n",nal);
		
		au_append(dec, startCode, 4) ;
		au_append(dec,src,len - RTP_HEADLEN);
		h265_au_mark(dec, nal);
		switch(nal){
			case 1:
				bFinishFrame = RTP_P;
				if(dec->hevcPPS->tiles_enabled_flag)
					dec->slice_P_counter++;
				break;
			case 32: // video parameter set (VPS)
			case 33: // sequence parameter set (SPS)
			case 34: // picture parameter set (PPS)
			case 39: // supplemental enhancement information (SEI)
				bFinishFrame=RTP_PPS;
				if(0){//nal==34
					if(1==parase_hevc_pps(src,len- RTP_HEADLEN,dec->rbsp_buf,dec->hevcPPS))	{
						dec->slice_I_counter=0;
						dec->slice_P_counter=0;
					}
				}
				break;
			default: // 4.4.1. Single NAL Unit Packets (p24)
				bFinishFrame=RTP_PKG;//单包数据
		}
	}
	return bFinishFrame;
}



int make_seqc_right(u_char *bufIN, size_t len, int chn ,decoder_t dec)
{
	unsigned short seqc=0;
	unsigned int timestamp;
	int newFrame=0;

	seqc = 0x00ff & (*(bufIN+6));
	seqc<<=8;
	seqc |=(*(bufIN+7));
	

	timestamp =  bufIN[11] & 0x00ff;
	timestamp |=((bufIN[10]& 0x000000FF)<<8);
	timestamp |=((bufIN[9]& 0x000000FF)<<16);
	timestamp |=((bufIN[8]& 0x000000FF)<<24);
	
	
	if((seqc !=(unsigned short) (dec->last_seqc+0x0001))){
		printf("dec>>>[%d] err [%d : %d]\n",chn,dec->last_seqc,seqc);
	}
	dec->last_seqc = seqc;
	
	if(dec->timestamp != timestamp){
		dec->timestamp = timestamp;
		if(dec->refused == 0)
		    dec->time40ms+=39800;
	}
	if((bufIN[5]&0x80) )newFrame=1;
	return newFrame;
}
