// SPDX-License-Identifier: GPL-2.0+
/*
 * SBI MPXY (Message Proxy) Generic Library
 *
 * Copyright (c) 2026, Rahul Pathak <rahul.pathak@oss.qualcomm.com>
 */

#include <errno.h>
#include <log.h>
#include <malloc.h>
#include <asm/sbi.h>
#include <linux/string.h>

/* Maximum number of registered protocol drivers */
#define MPXY_MAX_PROTOS		8

/*
 * MPXY Context
 */
struct mpxy_context {
	phys_addr_t		 shmem_addr;
	u32			 shmem_size;
	struct mpxy_channel	 channels[SBI_MPXY_MAX_CHANNELS];
	int			 channel_count;
};

static struct mpxy_context mpxy_ctx;
static int mpxy_proto_count;
static const struct mpxy_proto_ops *mpxy_protos[MPXY_MAX_PROTOS];

static bool mpxy_probe_done;
static bool mpxy_available;

/**
 * Protocol registration
 */
int sbi_mpxy_register_proto(const struct mpxy_proto_ops *ops)
{
	if (!ops)
		return -EINVAL;

	if (mpxy_proto_count >= MPXY_MAX_PROTOS) {
		log_err("sbi_mpxy: protocol table full, cannot register %s\n",
			ops->name ? ops->name : "unknown");
		return -ENOSPC;
	}

	mpxy_protos[mpxy_proto_count++] = ops;
	return 0;
}

/** 
 * Return MPXY shared memory pointer
 */
static inline u32 *shmem_ptr(void)
{
	return (u32 *)(uintptr_t)mpxy_ctx.shmem_addr;
}

/**
 * Probe MPXY extension
 */
static int mpxy_check_extension(void)
{
	long ret;

	ret = sbi_get_spec_version();
	if (ret < 0 || sbi_spec_is_0_1(ret)) {
		log_err("sbi_mpxy: SBI v0.2+ not detected\n");
		return -ENOTSUPP;
	}

	ret = sbi_probe_extension(SBI_EXT_MPXY);
	if (ret <= 0) {
		log_err("sbi_mpxy: MPXY extension not available\n");
		return -ENOTSUPP;
	}

	return 0;
}

/**
 * Setup the MPXY shared memory
 */
static int mpxy_setup_shmem(void)
{
	struct sbiret ret;

	ret = sbi_ecall(SBI_EXT_MPXY, SBI_EXT_MPXY_GET_SHMEM_SIZE,
			0, 0, 0, 0, 0, 0);
	if (ret.error) {
		log_err("sbi_mpxy: GET_SHMEM_SIZE failed (%ld)\n", ret.error);
		return -EINVAL;
	}

	mpxy_ctx.shmem_size = ret.value;

	mpxy_ctx.shmem_addr = (phys_addr_t)(uintptr_t)memalign(SBI_MPXY_SHMEM_ALIGN,
								mpxy_ctx.shmem_size);
	if (!mpxy_ctx.shmem_addr) {
		log_err("sbi_mpxy: failed to allocate %u bytes for shmem\n",
			mpxy_ctx.shmem_size);
		return -ENOMEM;
	}

	ret = sbi_ecall(SBI_EXT_MPXY, SBI_EXT_MPXY_SET_SHMEM,
			mpxy_ctx.shmem_addr, 0, 0, 0, 0, 0);
	if (ret.error) {
		log_err("sbi_mpxy: SET_SHMEM failed (%ld)\n", ret.error);
		free((void *)(uintptr_t)mpxy_ctx.shmem_addr);
		mpxy_ctx.shmem_addr = 0;
		return -EINVAL;
	}

	log_debug("sbi_mpxy: shmem at 0x%llx, size %u\n",
		  (unsigned long long)mpxy_ctx.shmem_addr,
		  mpxy_ctx.shmem_size);

	return 0;
}

/**
 * Get MPXY channels present in the system
 */
static int mpxy_scan_channels(void)
{
	struct sbiret ret;
	u32 *shmem = shmem_ptr();
	u32 start = 0, total = 0;
	u32 remaining, returned;
	int i;

	do {
		ret = sbi_ecall(SBI_EXT_MPXY, SBI_EXT_MPXY_GET_CHANNEL_IDS,
				start, 0, 0, 0, 0, 0);
		if (ret.error) {
			log_err("sbi_mpxy: GET_CHANNEL_IDS failed (%ld)\n",
				ret.error);
			return -EINVAL;
		}

		/**
		 * shmem layout:
		 *	[0] remaining channel count
		 *	[1] returned channel count this call
		 *	[2..2+returned-1] channel IDs
		 */
		remaining = shmem[0];
		returned  = shmem[1];

		for (i = 0; i < returned; i++) {
			if (total >= SBI_MPXY_MAX_CHANNELS) {
				log_warning("sbi_mpxy: channel table full, "
					    "truncating at %d\n",
					    SBI_MPXY_MAX_CHANNELS);
				goto done;
			}
			mpxy_ctx.channels[total].channel_id = shmem[2 + i];
			total++;
		}

		start += returned;

	} while (remaining);

done:
	mpxy_ctx.channel_count = total;
	log_debug("sbi_mpxy: found %d channel(s)\n", total);
	return 0;
}

/**
 * Read the MPXY standard attributes
 */
static int mpxy_read_std_attrs(struct mpxy_channel *chan)
{
	struct sbiret ret;

	ret = sbi_ecall(SBI_EXT_MPXY, SBI_EXT_MPXY_READ_ATTRS,
			chan->channel_id, 0,
			sizeof(struct sbi_mpxy_channel_attrs) / sizeof(u32),
			0, 0, 0);
	if (ret.error) {
		log_err("sbi_mpxy: READ_ATTRS failed for channel 0x%x (%ld)\n",
			chan->channel_id, ret.error);
		return -EINVAL;
	}

	memcpy(&chan->std_attrs, shmem_ptr(),
	       sizeof(struct sbi_mpxy_channel_attrs));

	return 0;
}

/**
 * Bind the Message Protocol with its driver implementation
 */
static void mpxy_bind_protocols(void)
{
	int i, j;

	for (i = 0; i < mpxy_ctx.channel_count; i++) {
		struct mpxy_channel *chan = &mpxy_ctx.channels[i];

		chan->proto = NULL;
		for (j = 0; j < mpxy_proto_count; j++) {
			if (mpxy_protos[j]->proto_id ==
			    chan->std_attrs.msg_proto_id) {
				chan->proto = mpxy_protos[j];
				break;
			}
		}

		if (!chan->proto)
			log_warning("sbi_mpxy: no driver for channel 0x%x "
				    "protocol 0x%x\n",
				    chan->channel_id,
				    chan->std_attrs.msg_proto_id);
		else
			log_debug("sbi_mpxy: channel 0x%x bound to %s\n",
				  chan->channel_id, chan->proto->name);
	}
}

int sbi_mpxy_probe(void)
{
	int i, ret;

	if (mpxy_probe_done)
		return mpxy_available ? 0 : -ENOTSUPP;

	mpxy_probe_done = true;

	ret = mpxy_check_extension();
	if (ret)
		goto fail;

	ret = mpxy_setup_shmem();
	if (ret)
		goto fail;

	ret = mpxy_scan_channels();
	if (ret)
		goto fail;

	for (i = 0; i < mpxy_ctx.channel_count; i++) {
		ret = mpxy_read_std_attrs(&mpxy_ctx.channels[i]);
		if (ret)
			goto fail;
	}

	mpxy_bind_protocols();

	mpxy_available = true;
	return 0;

fail:
	mpxy_available = false;
	return ret;
}

bool sbi_mpxy_is_available(void)
{
	return mpxy_available;
}

int sbi_mpxy_channel_count(void)
{
	return mpxy_ctx.channel_count;
}

struct mpxy_channel *sbi_mpxy_get_channel(int idx)
{
	if (idx < 0 || idx >= mpxy_ctx.channel_count)
		return NULL;
	return &mpxy_ctx.channels[idx];
}

struct mpxy_channel *sbi_mpxy_find_channel(u32 channel_id)
{
	int i;

	for (i = 0; i < mpxy_ctx.channel_count; i++) {
		if (mpxy_ctx.channels[i].channel_id == channel_id)
			return &mpxy_ctx.channels[i];
	}
	return NULL;
}

/**
 * Return pointer to the MPXY shared memory
 */
u32 *sbi_mpxy_shmem_ptr(void)
{
	if (!mpxy_available)
		return NULL;
	return (u32 *)(uintptr_t)mpxy_ctx.shmem_addr;
}

/**
 * Get the MPXY shared memory size
 */
u32 sbi_mpxy_shmem_size(void)
{
	return mpxy_ctx.shmem_size;
}

/**
 * Read Attribute
 */
int sbi_mpxy_read_attr(struct mpxy_channel *chan, u32 attr_id, u32 *attr_val)
{
	const u32 *attr_ptr;

	if (!chan || !attr_val)
		return -EINVAL;

	if (attr_id < SBI_MPXY_ATTR_STD_ATTR_MAX_IDX) {
		attr_ptr = (const u32 *)&chan->std_attrs;
		*attr_val = attr_ptr[attr_id];
		return 0;
	}

	if (attr_id >= SBI_MPXY_ATTR_MSGPROTO_ATTR_START &&
	    attr_id < SBI_MPXY_ATTR_MSGPROTO_ATTR_END) {
		if (!chan->proto || !chan->proto->readattr)
			return -ENOSYS;
		return chan->proto->readattr(chan, attr_id, attr_val);
	}

	return -EINVAL;
}

/**
 * Write Attribute
 */
int sbi_mpxy_write_attr(struct mpxy_channel *chan, u32 attr_id, u32 attr_val)
{
	if (!chan)
		return -EINVAL;

	if (attr_id < SBI_MPXY_ATTR_STD_ATTR_MAX_IDX) {
		return chan->proto->writeattr(chan, attr_id, attr_val);
	}

	if (attr_id >= SBI_MPXY_ATTR_MSGPROTO_ATTR_START &&
	    attr_id < SBI_MPXY_ATTR_MSGPROTO_ATTR_END) {
		if (!chan->proto || !chan->proto->writeattr)
			return -ENOSYS;
		return chan->proto->writeattr(chan, attr_id, attr_val);
	}

	return -EINVAL;
}

/**
 * Message send
 */ 
int sbi_mpxy_send(struct mpxy_channel *chan, u32 *tx, int tx_words,
		  u32 *rx, int *rx_words)
{
	if (!chan || !tx || !rx || !rx_words)
		return -EINVAL;

	if (!chan->proto || !chan->proto->send)
		return -ENOSYS;

	return chan->proto->send(chan, tx, tx_words, rx, rx_words);
}
