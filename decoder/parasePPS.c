#include "parasePPS.h"


static void bs_init(bitstream_t *bs, u_char *data, int size)
{
	bs->data = data;
	bs->size = size;
	bs->bit_pos = 0;
}

static int bs_eof(bitstream_t *bs)
{
	return (bs->bit_pos >= bs->size * 8);
}

static unsigned int bs_read_bits(bitstream_t *bs, int n)
{
	unsigned int val = 0;
	int i;
	for (i = 0; i < n; i++) {
		if (bs_eof(bs)) return 0;
		int byte_idx = bs->bit_pos / 8;
		int bit_idx  = 7 - (bs->bit_pos % 8);
		val = (val << 1) | ((bs->data[byte_idx] >> bit_idx) & 1);
		bs->bit_pos++;
	}
	return val;
}

static unsigned int bs_read_bit(bitstream_t *bs)
{
	return bs_read_bits(bs, 1);
}

/* unsigned exp-golomb: 0th order */
static unsigned int bs_read_ue(bitstream_t *bs)
{
	int leading_zeros = 0;
	while (!bs_eof(bs) && bs_read_bit(bs) == 0)
		leading_zeros++;
	if (leading_zeros == 0) return 0;
	unsigned int val = bs_read_bits(bs, leading_zeros);
	return (1 << leading_zeros) - 1 + val;
}

/* signed exp-golomb */
static int bs_read_se(bitstream_t *bs)
{
	unsigned int val = bs_read_ue(bs);
	if (val & 1)
		return (int)((val + 1) >> 1);
	else
		return -(int)(val >> 1);
}

/*
 * Remove emulation prevention bytes (0x00 0x00 0x03 -> 0x00 0x00)
 * Returns the new length after removal
 */
static int remove_emulation_prevention(u_char *src, int len, u_char *dst)
{
	int dst_len = 0;
	int i;
	for (i = 0; i < len; i++) {
		if (i + 2 < len && src[i] == 0x00 && src[i+1] == 0x00 && src[i+2] == 0x03) {
			dst[dst_len++] = 0x00;
			dst[dst_len++] = 0x00;
			i += 2; // skip 0x03
		} else {
			dst[dst_len++] = src[i];
		}
	}
	return dst_len;
}

/*
 * Parse H.264 SPS
 * Reference: ITU-T H.264 Section 7.3.2.1.1 seq_parameter_set_data()
 * 只解到 frame_cropping 为止，VUI 不解（我们要的 max_num_ref_frames 在很前面）
 */
int parase_h264_sps(u_char *buf, int len, u_char *rbsp_buf, H264SPS_t sps)
{
	bitstream_t bs;
	int rbsp_len;
	unsigned int chroma_format_idc = 1;          /* 未显式编码时默认 4:2:0 */
	unsigned int separate_colour_plane_flag = 0;
	unsigned int pic_width_in_mbs, pic_height_in_map_units;
	unsigned int crop_l = 0, crop_r = 0, crop_t = 0, crop_b = 0;
	unsigned int crop_unit_x, crop_unit_y;
	unsigned int i;

	if (buf == NULL || sps == NULL || rbsp_buf == NULL) return -1;
	if (len < 5) return -1;
	if ((buf[0] & 0x1f) != 7) return -1;         /* 不是 SPS */
	if (len > 256) len = 256;                    /* rbsp_buf 只有 256 字节；
	                                                需要的字段都在前 ~40 字节内 */

	memset(sps, 0, sizeof(struct H264SPS_st));

	/* 去防竞争字节，跳过 1 字节 NAL 头（H.264 是 1 字节，H.265 才是 2 字节） */
	rbsp_len = remove_emulation_prevention(buf + 1, len - 1, rbsp_buf);
	if (rbsp_len < 4) return -1;
	bs_init(&bs, rbsp_buf, rbsp_len);

	sps->profile_idc = bs_read_bits(&bs, 8);
	bs_read_bits(&bs, 8);                        /* constraint_set0..5 + reserved */
	sps->level_idc   = bs_read_bits(&bs, 8);
	sps->sps_id      = bs_read_ue(&bs);

	/* High / 422 / 444 等 profile 多出一段，必须跳过，否则后面全错位 */
	switch (sps->profile_idc) {
	case 100: case 110: case 122: case 244: case 44:
	case 83:  case 86:  case 118: case 128:
	case 138: case 139: case 134: case 135:
		chroma_format_idc = bs_read_ue(&bs);
		if (chroma_format_idc == 3)
			separate_colour_plane_flag = bs_read_bit(&bs);
		bs_read_ue(&bs);                         /* bit_depth_luma_minus8   */
		bs_read_ue(&bs);                         /* bit_depth_chroma_minus8 */
		bs_read_bit(&bs);                        /* qpprime_y_zero_transform_bypass_flag */
		if (bs_read_bit(&bs)) {                  /* seq_scaling_matrix_present_flag */
			unsigned int lists = (chroma_format_idc != 3) ? 8 : 12;
			for (i = 0; i < lists; i++) {
				if (bs_read_bit(&bs)) {          /* seq_scaling_list_present_flag[i] */
					unsigned int size = (i < 6) ? 16 : 64;
					int last = 8, next = 8;
					unsigned int j;
					for (j = 0; j < size; j++) {
						if (next) {
							next = (last + bs_read_se(&bs) + 256) % 256;
							if (next) last = next;
						}
					}
				}
			}
		}
		break;
	default:
		break;
	}

	sps->log2_max_frame_num = bs_read_ue(&bs) + 4;
	sps->pic_order_cnt_type = bs_read_ue(&bs);
	if (sps->pic_order_cnt_type == 0) {
		bs_read_ue(&bs);                         /* log2_max_pic_order_cnt_lsb_minus4 */
	} else if (sps->pic_order_cnt_type == 1) {
		unsigned int cnt;
		bs_read_bit(&bs);                        /* delta_pic_order_always_zero_flag */
		bs_read_se(&bs);                         /* offset_for_non_ref_pic */
		bs_read_se(&bs);                         /* offset_for_top_to_bottom_field */
		cnt = bs_read_ue(&bs);                   /* num_ref_frames_in_pic_order_cnt_cycle */
		if (cnt > 255) return -1;                /* 异常值，别让循环跑飞 */
		for (i = 0; i < cnt; i++) bs_read_se(&bs);
	}

	sps->max_num_ref_frames             = bs_read_ue(&bs);   /* ★ */
	sps->gaps_in_frame_num_allowed_flag = bs_read_bit(&bs);

	pic_width_in_mbs         = bs_read_ue(&bs) + 1;
	pic_height_in_map_units  = bs_read_ue(&bs) + 1;
	sps->frame_mbs_only_flag = bs_read_bit(&bs);
	if (!sps->frame_mbs_only_flag)
		bs_read_bit(&bs);                        /* mb_adaptive_frame_field_flag */
	bs_read_bit(&bs);                            /* direct_8x8_inference_flag */

	sps->coded_width  = pic_width_in_mbs * 16;
	sps->coded_height = pic_height_in_map_units * 16 * (2 - sps->frame_mbs_only_flag);

	if (bs_read_bit(&bs)) {                      /* frame_cropping_flag */
		crop_l = bs_read_ue(&bs);
		crop_r = bs_read_ue(&bs);
		crop_t = bs_read_ue(&bs);
		crop_b = bs_read_ue(&bs);
	}
	if (chroma_format_idc == 0 || separate_colour_plane_flag) {
		crop_unit_x = 1;
		crop_unit_y = 2 - sps->frame_mbs_only_flag;
	} else {
		crop_unit_x = (chroma_format_idc == 3) ? 1 : 2;              /* SubWidthC  */
		crop_unit_y = ((chroma_format_idc == 1) ? 2 : 1)             /* SubHeightC */
		              * (2 - sps->frame_mbs_only_flag);
	}
	sps->width  = sps->coded_width  - crop_unit_x * (crop_l + crop_r);
	sps->height = sps->coded_height - crop_unit_y * (crop_t + crop_b);

	/* 读越界时 bs_read_* 会静默返回 0，这里兜一下，防止报出假数据 */
	if (bs_eof(&bs)) return -1;
	if (sps->coded_width == 0 || sps->coded_height == 0) return -1;

	sps->valid = 1;
	return 0;
}


/*
 * Parse HEVC PPS using proper bitstream exp-golomb decoding
 * Reference: ITU-T H.265 Section 7.3.2.3
 */
int parase_hevc_pps(u_char *buf, int len, u_char *rbsp_buf,HEVCPPS_t hevcPPS)
{
	
	if (len < 4) return -1;

	/* Ensure rbsp_buf is large enough */
	if (rbsp_buf == NULL || 256 < len) {
	    return -1;
	}

	int rbsp_len;
	bitstream_t bs;

	/* Remove emulation prevention bytes, skip 2-byte NAL header */
	rbsp_len = remove_emulation_prevention(buf + 2, len - 2, rbsp_buf);
	bs_init(&bs, rbsp_buf, rbsp_len);

	/* pps_pic_parameter_set_id */
	unsigned int pps_id = bs_read_ue(&bs);
	/* pps_seq_parameter_set_id */
	hevcPPS->sps_id = bs_read_ue(&bs);

	/* dependent_slice_segments_enabled_flag */
	hevcPPS->dependent_slice_segments_enabled_flag = bs_read_bit(&bs);
	/* output_flag_present_flag */
	hevcPPS->output_flag_present_flag = bs_read_bit(&bs);
	/* num_extra_slice_header_bits */
	hevcPPS->num_extra_slice_header_bits = bs_read_bits(&bs, 3);
	/* sign_data_hiding_enabled_flag */
	hevcPPS->sign_data_hiding_flag = bs_read_bit(&bs);
	/* cabac_init_present_flag */
	hevcPPS->cabac_init_present_flag = bs_read_bit(&bs);

	/* num_ref_idx_l0_default_active_minus1 */
	hevcPPS->num_ref_idx_l0_default_active = bs_read_ue(&bs) + 1;
	/* num_ref_idx_l1_default_active_minus1 */
	hevcPPS->num_ref_idx_l1_default_active = bs_read_ue(&bs) + 1;

	/* init_qp_minus26 */
	hevcPPS->pic_init_qp_minus26 = bs_read_se(&bs);

	/* constrained_intra_pred_flag */
	hevcPPS->constrained_intra_pred_flag = bs_read_bit(&bs);
	/* transform_skip_enabled_flag */
	hevcPPS->transform_skip_enabled_flag = bs_read_bit(&bs);

	/* cu_qp_delta_enabled_flag */
	hevcPPS->cu_qp_delta_enabled_flag = bs_read_bit(&bs);
	if (hevcPPS->cu_qp_delta_enabled_flag) {
		/* diff_cu_qp_delta_depth */
		hevcPPS->diff_cu_qp_delta_depth = bs_read_ue(&bs);
	}

	/* pps_cb_qp_offset */
	hevcPPS->cb_qp_offset = bs_read_se(&bs);
	/* pps_cr_qp_offset */
	hevcPPS->cr_qp_offset = bs_read_se(&bs);

	/* pps_slice_chroma_qp_offsets_present_flag */
	hevcPPS->pic_slice_level_chroma_qp_offsets_present_flag = bs_read_bit(&bs);
	/* weighted_pred_flag */
	hevcPPS->weighted_pred_flag = bs_read_bit(&bs);
	/* weighted_bipred_flag */
	hevcPPS->weighted_bipred_flag = bs_read_bit(&bs);
	/* transquant_bypass_enabled_flag */
	hevcPPS->transquant_bypass_enable_flag = bs_read_bit(&bs);

	/* tiles_enabled_flag */
	hevcPPS->tiles_enabled_flag = bs_read_bit(&bs);
	/* entropy_coding_sync_enabled_flag */
	hevcPPS->entropy_coding_sync_enabled_flag = bs_read_bit(&bs);

	if (hevcPPS->tiles_enabled_flag) {
		/* num_tile_columns_minus1 */
		hevcPPS->num_tile_columns = bs_read_ue(&bs) + 1;
		/* num_tile_rows_minus1 */
		hevcPPS->num_tile_rows = bs_read_ue(&bs) + 1;

		printf("tiles_enabled: columns=%d rows=%d\r\n",
		       hevcPPS->num_tile_columns, hevcPPS->num_tile_rows);
	} else {
		hevcPPS->num_tile_columns = 1;
		hevcPPS->num_tile_rows = 1;
	}

	/* Reset slice counters when PPS is parsed */
	(void)pps_id;
	return (hevcPPS->tiles_enabled_flag) ? 1 : 0;
}