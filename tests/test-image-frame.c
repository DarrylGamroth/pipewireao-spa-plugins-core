/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <string.h>
#include <spa/utils/defs.h>
#include "image-frame.h"

struct test_buffer {
	struct spa_buffer buffer;
	struct spa_data data;
	struct spa_chunk chunk;
	struct spa_meta metas[3];
	struct spa_meta_header header;
	struct spa_meta_acquisition_identity identity;
	uint64_t opaque;
	uint8_t payload[64];
};
static void init_buffer(struct test_buffer *s)
{
	memset(s, 0, sizeof(*s));
	s->data = (struct spa_data) { .type = SPA_DATA_MemPtr, .data = s->payload,
		.maxsize = sizeof(s->payload), .chunk = &s->chunk };
	s->metas[0] = (struct spa_meta) { SPA_META_Header, sizeof(s->header), &s->header };
	s->metas[1] = (struct spa_meta) { SPA_META_AcquisitionIdentity, sizeof(s->identity), &s->identity };
	s->metas[2] = (struct spa_meta) { 0x3fe, sizeof(s->opaque), &s->opaque };
	s->buffer = (struct spa_buffer) { .n_metas = 3, .metas = s->metas,
		.n_datas = 1, .datas = &s->data };
}
static void test_preserve_and_reuse(void)
{
	struct test_buffer output;
	struct spa_meta_acquisition_identity identity = {
		.flags = SPA_META_RECORD_VALID, .domain = { 1 },
		.generation = UINT64_MAX, .sequence = UINT64_MAX - 1 };
	uint64_t opaque = UINT64_MAX;
	struct spa_meta source[] = {
		{ SPA_META_AcquisitionIdentity, sizeof(identity), &identity },
		{ 0x3fe, sizeof(opaque), &opaque },
	};
	struct pwao_image_frame frame = { .size = 32, .offset = 4, .stride = 8,
		.header_flags = SPA_META_HEADER_FLAG_MARKER, .header_offset = 12,
		.chunk_flags = SPA_CHUNK_FLAG_CORRUPTED,
		.sequence = 123, .pts = 17, .metas = source, .n_metas = 2 };
	init_buffer(&output);
	spa_assert_se(pwao_image_frame_write(&output.buffer, &frame, PWAO_IMAGE_FRAME_REQUIRE_HEADER) == 0);
	spa_assert_se(output.header.seq == 123 && output.header.pts == 17);
	spa_assert_se(output.identity.sequence == UINT64_MAX - 1 && output.identity.generation == UINT64_MAX);
	spa_assert_se(output.opaque == UINT64_MAX);
	spa_assert_se(output.chunk.offset == 4 && output.chunk.size == 32 && output.chunk.stride == 8);
	spa_assert_se(output.chunk.flags == SPA_CHUNK_FLAG_CORRUPTED);
	spa_assert_se(output.header.flags == SPA_META_HEADER_FLAG_MARKER && output.header.offset == 12);
	/* The source remains unchanged, including an optional opaque payload. */
	spa_assert_se(identity.sequence == UINT64_MAX - 1 && opaque == UINT64_MAX);
	frame.metas = NULL; frame.n_metas = 0; frame.pts = SPA_TIME_INVALID;
	spa_assert_se(pwao_image_frame_write(&output.buffer, &frame, 0) == 0);
	spa_assert_se(output.identity.flags == 0 && output.identity.sequence == 0 && output.opaque == 0);
	spa_assert_se(output.header.pts == SPA_TIME_INVALID);
}
static void test_rejection_before_publication(void)
{
	struct test_buffer output;
	struct spa_meta_acquisition_identity identity = { 0 };
	struct spa_meta source = { SPA_META_AcquisitionIdentity, sizeof(identity), &identity };
	struct spa_meta_requirement requirement = { SPA_META_AcquisitionIdentity, sizeof(identity), SPA_META_REQUIREMENT_REQUIRED, 0 };
	struct pwao_image_frame frame = { .size = 32, .metas = &source, .n_metas = 1,
		.required_records = &requirement, .n_required_records = 1 };
	init_buffer(&output); output.header.seq = 91;
	spa_assert_se(pwao_image_frame_write(&output.buffer, &frame, 0) == -EINVAL);
	spa_assert_se(output.header.seq == 91 && output.chunk.size == 0);
	identity = (struct spa_meta_acquisition_identity) { .flags = SPA_META_RECORD_VALID, .domain = { 1 } };
	output.buffer.n_metas = 1;
	spa_assert_se(pwao_image_frame_write(&output.buffer, &frame, 0) == -ENOSPC);
	spa_assert_se(output.header.seq == 91 && output.chunk.size == 0);
	output.buffer.n_metas = 3; frame.size = 65;
	spa_assert_se(pwao_image_frame_write(&output.buffer, &frame, 0) == -ENOSPC);
	frame.size = 32; frame.header_flags = UINT32_MAX;
	spa_assert_se(pwao_image_frame_write(&output.buffer, &frame, 0) == -EINVAL);
	frame.header_flags = 0;
	output.buffer.n_metas = 0;
	spa_assert_se(pwao_image_frame_write(&output.buffer, &frame,
			PWAO_IMAGE_FRAME_REQUIRE_HEADER) == -ENOTSUP);
	spa_assert_se(output.header.seq == 91 && output.chunk.size == 0);
}
static void test_wide_chunk(void)
{
	struct test_buffer output;

	/* Only the descriptor is published. No payload memory is accessed. */
	init_buffer(&output);
	for (unsigned bit = 31; bit <= 32; bit++) {
		const uint64_t boundary = UINT64_C(1) << bit;
		for (uint64_t n = boundary - 1; n <= boundary + 1; n++) {
			struct pwao_image_frame frame = {
				.offset = n, .size = n, .stride = -(int64_t)n,
			};

			output.data.maxsize = 2 * n;
			spa_assert_se(pwao_image_frame_write(&output.buffer, &frame, 0) == 0);
			spa_assert_se(output.chunk.offset == n && output.chunk.size == n);
			spa_assert_se(output.chunk.stride == -(int64_t)n);
			frame.size++;
			spa_assert_se(pwao_image_frame_write(&output.buffer, &frame, 0) == -ENOSPC);
			frame.size = UINT64_MAX;
			spa_assert_se(pwao_image_frame_write(&output.buffer, &frame, 0) == -ENOSPC);
			spa_assert_se(output.chunk.size == n);
		}
	}
}

int main(void)
{
	test_preserve_and_reuse();
	test_rejection_before_publication();
	test_wide_chunk();
	return 0;
}
