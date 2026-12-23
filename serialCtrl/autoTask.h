
#ifndef _AUTOTASKS_H
#define _AUTOTASKS_H

#include "osal.h"

#define OSAL_PRINTF (flag_base) 
#define OSAL_VO (flag_base<<1) 


#define GPIO0_2_ON (flag_base) 
#define GPIO0_2_OFF (flag_base<<1) 
#define GPIO0_2_100MS (flag_base<<2) 
#define GPIO0_2_300MS (flag_base<<3) 
#define GPIO0_2_100MS_DONE (flag_base<<4) 
#define GPIO0_2_300MS_DONE (flag_base<<5)
#define GPIO0_2_100MS_CANCEL (flag_base<<6) 
#define GPIO0_2_300MS_CANCEL (flag_base<<7)
#define GPIO0_2_CLOSE  (flag_base<<8)

int osal_auto_vo(int task_id,int events);
int osal_set_io(int task_id,int events);


#endif
