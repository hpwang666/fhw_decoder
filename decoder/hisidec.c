

 /******************************************************************************

	Date        : 2020/5/1
    Author      : hpwang 
    Modification: Created file

******************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <sys/poll.h>
#include <sys/time.h>
#include <fcntl.h>
#include <errno.h>
#include <pthread.h>
#include <math.h>
#include <unistd.h>
#include <signal.h>

#include "vo.h"
#include "decoder.h"
#include "sys.h"

#undef  _DEBUG
#define _DEBUG
#ifdef _DEBUG
	#define debug(...) printf(__VA_ARGS__)
#else
	#define debug(...)
#endif 


//设计支持16通道的解码

FY_VOID vdec_handle_sig(FY_S32 signo)
{
    if (SIGINT == signo || SIGTSTP == signo)
    {
        //dec_sys_exit();
        printf("\033[0;31mprogram exit abnormally!\033[0;39m\n");
    }

    exit(0);
}



FY_S32 decode_h264(int dec_type)
{
	int i=0;
    FY_U32 u32BlkSize = 0;
	FY_S32 s32Ret=0;
    VB_CONF_S stVbConf ;

    PAYLOAD_TYPE_E pt_types[CHNS];
    memset(&stVbConf, 0, sizeof(VB_CONF_S));
    stVbConf.u32MaxPoolCnt = 1;

    /* 这个公共 VB 池只有 VGS 在用（vgs.c 里 VGS_CHN_MODE_AUTO 的输出帧从这里取块）。
     * VGS 输出尺寸 = VO 窗口矩形，1MUX 时最大即 VO 图层尺寸 1920x1080，
     * 所以块大小按 1920 x ALIGN(1080,64) 的 YUV420SP 给就够：1920*1088*3/2 = 3133440。
     * 原来给的 1920*1440*3/2 = 4147200，多分 33%，4 块白占约 3.9MB。
     * 注意：若日后 vo_init 改成 1080P 以外的更大输出（2560x1440 / 3840x2160），
     *       这里必须同步放大，否则 VGS 取不到块。 */
    //u32BlkSize = 2688*1520* 3/2;
    u32BlkSize = 1920 * 1088 * 3/2;
    stVbConf.astCommPool[0].u32BlkSize = u32BlkSize;
    stVbConf.astCommPool[0].u32BlkCnt = 4;

    sys_init(&stVbConf);
    vo_init(FY_TRUE, VO_OUTPUT_1080P60);

    for(i=0;i<CHNS;i++){
		if(dec_type==1){
			printf("decoder configed for H265\r\n");
			pt_types[i]=PT_H265;
		}
		else{
			printf("decoder configed for H264\r\n");
			pt_types[i]=PT_H264;
		}
    }
    vdec_start_mux_voChn_ext(CHNS, VO_MODE_4MUX, HD_WIDTH,HD_HEIGHT,\
		   					pt_types,3, 1,FY_VO_LAYER_VHD0,0);
    return s32Ret;
}
