// SPDX-License-Identifier: Apache-2.0
#include "HispJpeg.h"
#include "HispCamera.h"

#include <csetjmp>
#include <cstdio>
#include <cstdlib>
#include <jpeglib.h>

namespace marie {
namespace {

struct Encoder {
    jpeg_compress_struct jpeg{};
    jpeg_error_mgr error{};
    jmp_buf failure;
    unsigned char* output = nullptr;
    unsigned long length = 0;

    ~Encoder() {
        jpeg_destroy_compress(&jpeg);
        free(output);
    }
};

void onError(j_common_ptr common) {
    auto* encoder = static_cast<Encoder*>(common->client_data);
    longjmp(encoder->failure, 1);
}

bool compress(Encoder& encoder, const uint8_t* src, unsigned width, unsigned height,
              unsigned quality, uint8_t rotation) {
    auto& jpeg = encoder.jpeg;
    jpeg.err = jpeg_std_error(&encoder.error);
    encoder.error.error_exit = onError;
    jpeg.client_data = &encoder;
    if (setjmp(encoder.failure)) return false;
    jpeg_create_compress(&jpeg);
    jpeg_mem_dest(&jpeg, &encoder.output, &encoder.length);
    jpeg.image_width = width;
    jpeg.image_height = height;
    jpeg.input_components = 3;
    jpeg.in_color_space = JCS_YCbCr;
    jpeg_set_defaults(&jpeg);
    jpeg.raw_data_in = TRUE;
    jpeg_set_quality(&jpeg, quality, TRUE);
    jpeg_start_compress(&jpeg, TRUE);
    // TIFF IFD0 with a single SHORT-valued Orientation tag.
    const uint8_t exif[] = {'E','x','i','f',0,0,'I','I',42,0,8,0,0,0,
                            1,0,0x12,1,3,0,1,0,0,0,rotation,0,0,0,0,0,0,0};
    jpeg_write_marker(&jpeg, JPEG_APP0 + 1, exif, sizeof(exif));
    while (jpeg.next_scanline < height) {
        JSAMPROW y[16], cb[8], cr[8];
        uint8_t u[8][StillWidth/2], v[8][StillWidth/2];
        for (unsigned row = 0; row < 16; ++row)
            y[row] = const_cast<JSAMPROW>(src + (jpeg.next_scanline + row) * width);
        for (unsigned row = 0; row < 8; ++row) {
            const auto* uv = src + width*height + (jpeg.next_scanline/2 + row)*width;
            cb[row] = u[row];
            cr[row] = v[row];
            for (unsigned x = 0; x < width/2; ++x) {
                u[row][x] = uv[2*x];
                v[row][x] = uv[2*x+1];
            }
        }
        JSAMPARRAY planes[] = {y, cb, cr};
        if (jpeg_write_raw_data(&jpeg, planes, 16) != 16) return false;
    }
    jpeg_finish_compress(&jpeg);
    return true;
}
} // namespace

bool encodeJpeg(const std::vector<uint8_t>& nv12, unsigned width, unsigned height,
                unsigned quality, int orientation,
                std::vector<uint8_t>& jpeg) {
    if (!((width == 640 && height == 480) || (width == StillWidth && height == StillHeight)) ||
        nv12.size() != width*height*3/2 || !quality || quality > 100 ||
        orientation < 0 || orientation > 270 || orientation % 90) return false;
    constexpr uint8_t rotations[] = {1, 6, 3, 8};
    Encoder encoder;
    if (!compress(encoder, nv12.data(), width, height, quality, rotations[orientation/90])) return false;
    jpeg.assign(encoder.output, encoder.output + encoder.length);
    return true;
}
} // namespace marie
