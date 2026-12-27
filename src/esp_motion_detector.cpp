#include "mp_esp_dl.hpp"
#include "esp_heap_caps.h"
#include "motion_detect.hpp"
#include <cstring>

#if MP_DL_MOTION_DETECTOR_ENABLED

namespace mp_esp_dl::MotionDetector {

struct MP_MotionDetector {
    mp_obj_base_t base;
    dl::image::img_t img;
    uint8_t *prev_buf;
    size_t prev_buf_size;
    bool has_prev;
    int stride;
    uint8_t threshold;
};

static void free_prev_buf(MP_MotionDetector *self) {
    if (self->prev_buf) {
        heap_caps_free(self->prev_buf);
        self->prev_buf = nullptr;
        self->prev_buf_size = 0;
    }
    self->has_prev = false;
}

static mp_obj_t motion_detector_make_new(const mp_obj_type_t *type, size_t n_args, size_t n_kw, const mp_obj_t *args) {
    enum { ARG_img_width, ARG_img_height, ARG_pixel_format, ARG_stride, ARG_threshold };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_width, MP_ARG_INT, {.u_int = 320} },
        { MP_QSTR_height, MP_ARG_INT, {.u_int = 240} },
        { MP_QSTR_pixel_format, MP_ARG_INT, {.u_int = dl::image::DL_IMAGE_PIX_TYPE_RGB888} },
        { MP_QSTR_stride, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = 8} },
        { MP_QSTR_threshold, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = 15} },
    };

    mp_arg_val_t parsed_args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all_kw_array(n_args, n_kw, args, MP_ARRAY_SIZE(allowed_args), allowed_args, parsed_args);

    int width = parsed_args[ARG_img_width].u_int;
    int height = parsed_args[ARG_img_height].u_int;
    int stride = parsed_args[ARG_stride].u_int;
    int threshold = parsed_args[ARG_threshold].u_int;
    if (width <= 0 || height <= 0) {
        mp_raise_ValueError(MP_ERROR_TEXT("width and height must be positive"));
    }
    if (stride <= 0) {
        mp_raise_ValueError(MP_ERROR_TEXT("stride must be positive"));
    }
    if (threshold < 0 || threshold > 255) {
        mp_raise_ValueError(MP_ERROR_TEXT("threshold must be 0..255"));
    }

    MP_MotionDetector *self = mp_obj_malloc_with_finaliser(MP_MotionDetector, type);
    self->img.width = width;
    self->img.height = height;
    self->img.pix_type = static_cast<dl::image::pix_type_t>(parsed_args[ARG_pixel_format].u_int);
    self->img.data = nullptr;
    self->prev_buf = nullptr;
    self->prev_buf_size = 0;
    self->has_prev = false;
    self->stride = stride;
    self->threshold = static_cast<uint8_t>(threshold);

    return MP_OBJ_FROM_PTR(self);
}

static mp_obj_t motion_detector_del(mp_obj_t self_in) {
    MP_MotionDetector *self = static_cast<MP_MotionDetector *>(MP_OBJ_TO_PTR(self_in));
    free_prev_buf(self);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1_CXX(motion_detector_del_obj, motion_detector_del);

static mp_obj_t motion_detector_reset(mp_obj_t self_in) {
    MP_MotionDetector *self = static_cast<MP_MotionDetector *>(MP_OBJ_TO_PTR(self_in));
    self->has_prev = false;
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1_CXX(motion_detector_reset_obj, motion_detector_reset);

static void motion_detector_attr(mp_obj_t self_in, qstr attr, mp_obj_t *dest) {
    MP_MotionDetector *self = static_cast<MP_MotionDetector *>(MP_OBJ_TO_PTR(self_in));
    if (dest[0] == MP_OBJ_NULL) {
        switch (attr) {
            case MP_QSTR_width:
                dest[0] = mp_obj_new_int(self->img.width);
                return;
            case MP_QSTR_height:
                dest[0] = mp_obj_new_int(self->img.height);
                return;
            case MP_QSTR_pixel_format:
                dest[0] = mp_obj_new_int(self->img.pix_type);
                return;
            case MP_QSTR_stride:
                dest[0] = mp_obj_new_int(self->stride);
                return;
            case MP_QSTR_threshold:
                dest[0] = mp_obj_new_int(self->threshold);
                return;
            default:
                dest[1] = MP_OBJ_SENTINEL;
                return;
        }
    } else if (dest[1] != MP_OBJ_NULL) {
        switch (attr) {
            case MP_QSTR_width:
                self->img.width = mp_obj_get_int(dest[1]);
                free_prev_buf(self);
                break;
            case MP_QSTR_height:
                self->img.height = mp_obj_get_int(dest[1]);
                free_prev_buf(self);
                break;
            case MP_QSTR_pixel_format:
                self->img.pix_type = static_cast<dl::image::pix_type_t>(mp_obj_get_int(dest[1]));
                free_prev_buf(self);
                break;
            case MP_QSTR_stride: {
                int s = mp_obj_get_int(dest[1]);
                if (s <= 0) {
                    mp_raise_ValueError(MP_ERROR_TEXT("stride must be positive"));
                }
                self->stride = s;
                break;
            }
            case MP_QSTR_threshold: {
                int t = mp_obj_get_int(dest[1]);
                if (t < 0 || t > 255) {
                    mp_raise_ValueError(MP_ERROR_TEXT("threshold must be 0..255"));
                }
                self->threshold = static_cast<uint8_t>(t);
                break;
            }
            default:
                return;
        }
        dest[0] = MP_OBJ_NULL;
    }
}

static mp_obj_t motion_detector_run(size_t n_args, const mp_obj_t *args) {
    MP_MotionDetector *self = static_cast<MP_MotionDetector *>(MP_OBJ_TO_PTR(args[0]));
    size_t expected_size = self->img.bytes();

    mp_buffer_info_t buf1;
    mp_get_buffer_raise(args[1], &buf1, MP_BUFFER_READ);
    if (buf1.len != expected_size) {
        mp_raise_ValueError(MP_ERROR_TEXT("Frame buffer size does not match the image size with the selected pixel format."));
    }

    if (n_args == 3) {
        mp_buffer_info_t buf2;
        mp_get_buffer_raise(args[2], &buf2, MP_BUFFER_READ);
        if (buf2.len != expected_size) {
            mp_raise_ValueError(MP_ERROR_TEXT("Second frame buffer size does not match."));
        }
        dl::image::img_t img1 = self->img;
        dl::image::img_t img2 = self->img;
        img1.data = buf1.buf;
        img2.data = buf2.buf;
        uint32_t pts = dl::image::get_moving_point_number(img1, img2, self->stride, self->threshold);
        if (pts == (uint32_t)-1) {
            mp_raise_ValueError(MP_ERROR_TEXT("Unsupported pixel format for motion detection."));
        }
        return mp_obj_new_int_from_uint(pts);
    }

    if (!self->prev_buf || self->prev_buf_size != expected_size) {
        free_prev_buf(self);
        self->prev_buf = static_cast<uint8_t *>(heap_caps_malloc(expected_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!self->prev_buf) {
            self->prev_buf = static_cast<uint8_t *>(heap_caps_malloc(expected_size, MALLOC_CAP_DEFAULT | MALLOC_CAP_8BIT));
        }
        if (!self->prev_buf) {
            mp_raise_msg(&mp_type_MemoryError, MP_ERROR_TEXT("Failed to allocate previous frame buffer."));
        }
        self->prev_buf_size = expected_size;
    }

    if (!self->has_prev) {
        memcpy(self->prev_buf, buf1.buf, expected_size);
        self->has_prev = true;
        return MP_OBJ_NEW_SMALL_INT(0);
    }

    dl::image::img_t prev_img = self->img;
    dl::image::img_t curr_img = self->img;
    prev_img.data = self->prev_buf;
    curr_img.data = buf1.buf;

    uint32_t pts = dl::image::get_moving_point_number(prev_img, curr_img, self->stride, self->threshold);
    if (pts == (uint32_t)-1) {
        mp_raise_ValueError(MP_ERROR_TEXT("Unsupported pixel format for motion detection."));
    }

    memcpy(self->prev_buf, buf1.buf, expected_size);
    return mp_obj_new_int_from_uint(pts);
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN_CXX(motion_detector_run_obj, 2, 3, motion_detector_run);

static const mp_rom_map_elem_t motion_detector_locals_dict_table[] = {
    { MP_ROM_QSTR(MP_QSTR_run), MP_ROM_PTR(&motion_detector_run_obj) },
    { MP_ROM_QSTR(MP_QSTR_reset), MP_ROM_PTR(&motion_detector_reset_obj) },
    { MP_ROM_QSTR(MP_QSTR___del__), MP_ROM_PTR(&motion_detector_del_obj) },
};
static MP_DEFINE_CONST_DICT(motion_detector_locals_dict, motion_detector_locals_dict_table);

static void print(const mp_print_t *print, mp_obj_t self_in, mp_print_kind_t kind) {
    mp_printf(print, "Motion detector object");
}

} // namespace mp_esp_dl::MotionDetector

MP_DEFINE_CONST_OBJ_TYPE(
    mp_motion_detector_type,
    MP_QSTR_MotionDetector,
    MP_TYPE_FLAG_NONE,
    make_new, (const void *)mp_esp_dl::MotionDetector::motion_detector_make_new,
    print, (const void *)mp_esp_dl::MotionDetector::print,
    attr, (const void *)mp_esp_dl::MotionDetector::motion_detector_attr,
    locals_dict, &mp_esp_dl::MotionDetector::motion_detector_locals_dict
);

#endif // MP_DL_MOTION_DETECTOR_ENABLED
