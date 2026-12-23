#ifndef _PARASE_H
#define _PARASE_H

#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>

/*
 * Bitstream reader for exp-golomb and fixed-length code parsing
 */


typedef struct HEVCPPS_st *HEVCPPS_t;
typedef struct H264SPS_st *H264SPS_t;

typedef struct {
	u_char *data;
	int     size;    // total bytes
	int     bit_pos; // current bit position
} bitstream_t;


/* H.264 SPS 里和解码器资源分配相关的字段
 * 参考 ITU-T H.264 7.3.2.1.1 seq_parameter_set_data() */
struct H264SPS_st {
	unsigned int  sps_id;
	unsigned int  profile_idc;
	unsigned int  level_idc;
	unsigned int  log2_max_frame_num;
	unsigned int  pic_order_cnt_type;
	unsigned int  max_num_ref_frames;           /* ★ 码流要求的参考帧数（DPB 大小） */
	unsigned int  gaps_in_frame_num_allowed_flag;
	unsigned int  frame_mbs_only_flag;
	unsigned int  coded_width;                  /* 宏块对齐的编码宽高，VB 块要按它算 */
	unsigned int  coded_height;
	unsigned int  width;                        /* frame_cropping 裁剪后的显示宽高 */
	unsigned int  height;
	unsigned int  valid;                        /* 1 = 以上字段可信 */
};


struct HEVCPPS_st {
    unsigned int sps_id; ///< seq_parameter_set_id

    uint8_t sign_data_hiding_flag;

    uint8_t cabac_init_present_flag;

    int num_ref_idx_l0_default_active; ///< num_ref_idx_l0_default_active_minus1 + 1
    int num_ref_idx_l1_default_active; ///< num_ref_idx_l1_default_active_minus1 + 1
    int pic_init_qp_minus26;

    uint8_t constrained_intra_pred_flag;
    uint8_t transform_skip_enabled_flag;

    uint8_t cu_qp_delta_enabled_flag;
    int diff_cu_qp_delta_depth;

    int cb_qp_offset;
    int cr_qp_offset;
    uint8_t pic_slice_level_chroma_qp_offsets_present_flag;
    uint8_t weighted_pred_flag;
    uint8_t weighted_bipred_flag;
    uint8_t output_flag_present_flag;
    uint8_t transquant_bypass_enable_flag;

    uint8_t dependent_slice_segments_enabled_flag;
    uint8_t tiles_enabled_flag;
    uint8_t entropy_coding_sync_enabled_flag;

    int num_tile_columns;   ///< num_tile_columns_minus1 + 1
    int num_tile_rows;      ///< num_tile_rows_minus1 + 1
    uint8_t uniform_spacing_flag;
    uint8_t loop_filter_across_tiles_enabled_flag;

    uint8_t seq_loop_filter_across_slices_enabled_flag;

    uint8_t deblocking_filter_control_present_flag;
    uint8_t deblocking_filter_override_enabled_flag;
    uint8_t m_inferScalingListFlag;
    int m_scalingListRefLayerId; 
    uint8_t disable_dbf;
    int8_t beta_offset;    ///< beta_offset_div2 * 2
    int8_t tc_offset;      ///< tc_offset_div2 * 2

    uint8_t scaling_list_data_present_flag;
    //ScalingList scaling_list;

    uint8_t lists_modification_present_flag;
    int log2_parallel_merge_level; ///< log2_parallel_merge_level_minus2 + 2
    int num_extra_slice_header_bits;
    uint8_t slice_header_extension_present_flag;
    uint8_t log2_max_transform_skip_block_size;
    uint8_t cross_component_prediction_enabled_flag;
    uint8_t chroma_qp_offset_list_enabled_flag;
    uint8_t diff_cu_chroma_qp_offset_depth;
    uint8_t chroma_qp_offset_list_len_minus1;
    int8_t  cb_qp_offset_list[5];
    int8_t  cr_qp_offset_list[5];
    uint8_t log2_sao_offset_scale_luma;
    uint8_t log2_sao_offset_scale_chroma;


    // Inferred parameters
    unsigned int *column_width;  ///< ColumnWidth
    unsigned int *row_height;    ///< RowHeight
    int *col_idxX;

    int *ctb_addr_rs_to_ts; ///< CtbAddrRSToTS
    int *ctb_addr_ts_to_rs; ///< CtbAddrTSToRS
    int *ctb_row_to_rs;
    int *tile_id;           ///< TileId
    int *tile_width;           ///< TileWidth
    int *tile_pos_rs;       ///< TilePosRS
    int *min_tb_addr_zs;    ///< MinTbAddrZS
    int *min_tb_addr_zs_tab;///< MinTbAddrZS

};


int parase_hevc_pps(u_char *buf, int len, u_char *rbsp_buf,HEVCPPS_t hevcPPS);

/* 解析一个 H.264 SPS NAL（buf[0] 是含 nal_unit_type=7 的 NAL 头，不带起始码）
 * rbsp_buf 需要至少 256 字节（decoder.c 里已按 256 分配）
 * 返回 0 成功，-1 失败 */
int parase_h264_sps(u_char *buf, int len, u_char *rbsp_buf, H264SPS_t sps);


#endif
