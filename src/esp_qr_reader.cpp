#include "mp_esp_dl.hpp"
#include "freertos/idf_additions.h"
#include "quirc.h"
#include <cstring>

#if MP_DL_QR_READER_ENABLED

namespace mp_esp_dl::QRReader {

struct MP_QRReader {
    mp_obj_base_t base;
    dl::image::img_t img;
    struct quirc *qr_context;
    uint8_t *grayscale_buffer;
    bool rgb565_big_endian;
};

static void rgb888_to_grayscale(const uint8_t *rgb, uint8_t *gray, int width, int height) {
    for (int i = 0; i < width * height; i++) {
        gray[i] = (uint8_t)(0.299f * rgb[i * 3] + 0.587f * rgb[i * 3 + 1] + 0.114f * rgb[i * 3 + 2]);
    }
}

static void rgb565_to_grayscale(const uint8_t *rgb565, uint8_t *gray, int width, int height, bool big_endian) {
    const uint16_t *pixels = (const uint16_t *)rgb565;
    for (int i = 0; i < width * height; i++) {
        uint16_t pixel = pixels[i];
        uint8_t r, g, b;
        if (big_endian) {
            r = pixel & 0xF8;
            g = ((pixel & 0x7) << 5) | ((pixel & 0xE000) >> 11);
            b = (pixel & 0x1F00) >> 5;
        } else {
            r = (pixel & 0xF800) >> 8;
            g = (pixel & 0x7E0) >> 3;
            b = (pixel & 0x1F) << 3;
        }
        gray[i] = (uint8_t)(0.299f * r + 0.587f * g + 0.114f * b);
    }
}

static uint8_t *get_grayscale_data(MP_QRReader *self) {
    if (self->img.pix_type == dl::image::DL_IMAGE_PIX_TYPE_GRAY) {
        return static_cast<uint8_t *>(self->img.data);
    }
    if (!self->grayscale_buffer) {
        self->grayscale_buffer = (uint8_t *)malloc(self->img.width * self->img.height);
        if (!self->grayscale_buffer) {
            mp_raise_msg(&mp_type_MemoryError, MP_ERROR_TEXT("Failed to allocate grayscale buffer"));
        }
    }

    if (self->img.pix_type == dl::image::DL_IMAGE_PIX_TYPE_RGB888) {
        rgb888_to_grayscale(static_cast<const uint8_t *>(self->img.data), self->grayscale_buffer, self->img.width, self->img.height);
    } else if (self->img.pix_type == dl::image::DL_IMAGE_PIX_TYPE_RGB565BE) {
        rgb565_to_grayscale(static_cast<const uint8_t *>(self->img.data), self->grayscale_buffer, self->img.width, self->img.height, true);
    } else if (self->img.pix_type == dl::image::DL_IMAGE_PIX_TYPE_RGB565LE) {
        rgb565_to_grayscale(static_cast<const uint8_t *>(self->img.data), self->grayscale_buffer, self->img.width, self->img.height, false);
    } else {
        mp_raise_ValueError(MP_ERROR_TEXT("Unsupported pixel format for QR detection"));
    }

    return self->grayscale_buffer;
}

static mp_obj_t qr_reader_make_new(const mp_obj_type_t *type, size_t n_args, size_t n_kw, const mp_obj_t *args) {
    enum { ARG_img_width, ARG_img_height, ARG_pixel_format, ARG_rgb565_big_endian };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_width, MP_ARG_INT, {.u_int = 320} },
        { MP_QSTR_height, MP_ARG_INT, {.u_int = 240} },
        { MP_QSTR_pixel_format, MP_ARG_INT, {.u_int = dl::image::DL_IMAGE_PIX_TYPE_RGB888} },
        { MP_QSTR_rgb565_big_endian, MP_ARG_OBJ, {.u_obj = mp_const_none} },
    };

    mp_arg_val_t parsed_args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all_kw_array(n_args, n_kw, args, MP_ARRAY_SIZE(allowed_args), allowed_args, parsed_args);

    if (parsed_args[ARG_img_width].u_int <= 0 || parsed_args[ARG_img_height].u_int <= 0) {
        mp_raise_ValueError(MP_ERROR_TEXT("width and height must be positive"));
    }

    MP_QRReader *self = mp_obj_malloc_with_finaliser(MP_QRReader, type);
    self->qr_context = quirc_new();
    if (!self->qr_context) {
        mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("Failed to create QR context"));
    }

    self->img.width = parsed_args[ARG_img_width].u_int;
    self->img.height = parsed_args[ARG_img_height].u_int;
    self->img.pix_type = static_cast<dl::image::pix_type_t>(parsed_args[ARG_pixel_format].u_int);
    self->img.data = nullptr;
    self->grayscale_buffer = nullptr;

    if (parsed_args[ARG_rgb565_big_endian].u_obj != mp_const_none) {
        self->rgb565_big_endian = mp_obj_is_true(parsed_args[ARG_rgb565_big_endian].u_obj);
        if (self->img.pix_type == dl::image::DL_IMAGE_PIX_TYPE_RGB565BE && !self->rgb565_big_endian) {
            self->img.pix_type = dl::image::DL_IMAGE_PIX_TYPE_RGB565LE;
        } else if (self->img.pix_type == dl::image::DL_IMAGE_PIX_TYPE_RGB565LE && self->rgb565_big_endian) {
            self->img.pix_type = dl::image::DL_IMAGE_PIX_TYPE_RGB565BE;
        }
    } else {
        self->rgb565_big_endian = (self->img.pix_type != dl::image::DL_IMAGE_PIX_TYPE_RGB565LE);
    }

    if (quirc_resize(self->qr_context, self->img.width, self->img.height) < 0) {
        quirc_destroy(self->qr_context);
        self->qr_context = nullptr;
        mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("Failed to resize QR context"));
    }

    return MP_OBJ_FROM_PTR(self);
}

static mp_obj_t qr_reader_del(mp_obj_t self_in) {
    MP_QRReader *self = static_cast<MP_QRReader *>(MP_OBJ_TO_PTR(self_in));
    if (self->qr_context) {
        quirc_destroy(self->qr_context);
        self->qr_context = nullptr;
    }
    if (self->grayscale_buffer) {
        free(self->grayscale_buffer);
        self->grayscale_buffer = nullptr;
    }
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1_CXX(qr_reader_del_obj, qr_reader_del);

static void qr_reader_attr(mp_obj_t self_in, qstr attr, mp_obj_t *dest) {
    MP_QRReader *self = static_cast<MP_QRReader *>(MP_OBJ_TO_PTR(self_in));
    if (dest[0] == MP_OBJ_NULL) {
        switch (attr) {
            case MP_QSTR_width:
                dest[0] = mp_obj_new_int(self->img.width);
                break;
            case MP_QSTR_height:
                dest[0] = mp_obj_new_int(self->img.height);
                break;
            case MP_QSTR_pixel_format:
                dest[0] = mp_obj_new_int(self->img.pix_type);
                break;
            case MP_QSTR_rgb565_big_endian:
                dest[0] = mp_obj_new_bool(self->rgb565_big_endian);
                break;
            default:
                dest[1] = MP_OBJ_SENTINEL;
        }
    } else if (dest[1] != MP_OBJ_NULL) {
        switch (attr) {
            case MP_QSTR_width: {
                int new_w = mp_obj_get_int(dest[1]);
                if (quirc_resize(self->qr_context, new_w, self->img.height) < 0) {
                    mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("Failed to resize QR context"));
                }
                self->img.width = new_w;
                if (self->grayscale_buffer) {
                    free(self->grayscale_buffer);
                    self->grayscale_buffer = nullptr;
                }
                break;
            }
            case MP_QSTR_height: {
                int new_h = mp_obj_get_int(dest[1]);
                if (quirc_resize(self->qr_context, self->img.width, new_h) < 0) {
                    mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("Failed to resize QR context"));
                }
                self->img.height = new_h;
                if (self->grayscale_buffer) {
                    free(self->grayscale_buffer);
                    self->grayscale_buffer = nullptr;
                }
                break;
            }
            case MP_QSTR_pixel_format:
                self->img.pix_type = static_cast<dl::image::pix_type_t>(mp_obj_get_int(dest[1]));
                if (self->img.pix_type == dl::image::DL_IMAGE_PIX_TYPE_RGB565BE) {
                    self->rgb565_big_endian = true;
                } else if (self->img.pix_type == dl::image::DL_IMAGE_PIX_TYPE_RGB565LE) {
                    self->rgb565_big_endian = false;
                }
                break;
            case MP_QSTR_rgb565_big_endian:
                self->rgb565_big_endian = mp_obj_is_true(dest[1]);
                if (self->img.pix_type == dl::image::DL_IMAGE_PIX_TYPE_RGB565BE && !self->rgb565_big_endian) {
                    self->img.pix_type = dl::image::DL_IMAGE_PIX_TYPE_RGB565LE;
                } else if (self->img.pix_type == dl::image::DL_IMAGE_PIX_TYPE_RGB565LE && self->rgb565_big_endian) {
                    self->img.pix_type = dl::image::DL_IMAGE_PIX_TYPE_RGB565BE;
                }
                break;
            default:
                return;
        }
        dest[0] = MP_OBJ_NULL;
    }
}

static mp_obj_t qr_reader_detect(mp_obj_t self_in, mp_obj_t framebuffer_obj) {
    MP_QRReader *self = mp_esp_dl::get_and_validate_framebuffer<MP_QRReader>(self_in, framebuffer_obj);

    uint8_t *gray_data = get_grayscale_data(self);
    uint8_t *quirc_buffer = quirc_begin(self->qr_context, nullptr, nullptr);
    if (!quirc_buffer) {
        mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("Failed to get quirc buffer"));
    }

    memcpy(quirc_buffer, gray_data, self->img.width * self->img.height);
    quirc_end(self->qr_context);

    int num_codes = quirc_count(self->qr_context);
    if (num_codes == 0) {
        return mp_const_none;
    }

    mp_obj_t list = mp_obj_new_list(0, NULL);
    for (int i = 0; i < num_codes; i++) {
        struct quirc_code code;
        struct quirc_data data;
        quirc_extract(self->qr_context, i, &code);
        if (quirc_decode(&code, &data)) {
            continue;
        }

        mp_obj_t dict = mp_obj_new_dict(5);
        mp_obj_dict_store(dict, mp_obj_new_str_from_cstr("data"),
                          mp_obj_new_str((const char *)data.payload, data.payload_len));
        mp_obj_dict_store(dict, mp_obj_new_str_from_cstr("version"), mp_obj_new_int(data.version));

        const char *ecc_level;
        switch (data.ecc_level) {
            case QUIRC_ECC_LEVEL_L: ecc_level = "L"; break;
            case QUIRC_ECC_LEVEL_M: ecc_level = "M"; break;
            case QUIRC_ECC_LEVEL_Q: ecc_level = "Q"; break;
            case QUIRC_ECC_LEVEL_H: ecc_level = "H"; break;
            default: ecc_level = "Unknown"; break;
        }
        mp_obj_dict_store(dict, mp_obj_new_str_from_cstr("ecc_level"), mp_obj_new_str_from_cstr(ecc_level));

        mp_obj_t corners[4];
        int min_x = code.corners[0].x, min_y = code.corners[0].y;
        int max_x = code.corners[0].x, max_y = code.corners[0].y;
        for (int j = 0; j < 4; j++) {
            int cx = code.corners[j].x;
            int cy = code.corners[j].y;
            mp_obj_t corner[2] = { mp_obj_new_int(cx), mp_obj_new_int(cy) };
            corners[j] = mp_obj_new_tuple(2, corner);
            if (cx < min_x) min_x = cx;
            if (cy < min_y) min_y = cy;
            if (cx > max_x) max_x = cx;
            if (cy > max_y) max_y = cy;
        }
        mp_obj_dict_store(dict, mp_obj_new_str_from_cstr("corners"), mp_obj_new_tuple(4, corners));

        mp_obj_t box_tuple[4] = {
            mp_obj_new_int(min_x),
            mp_obj_new_int(min_y),
            mp_obj_new_int(max_x),
            mp_obj_new_int(max_y),
        };
        mp_obj_dict_store(dict, mp_obj_new_str_from_cstr("box"), mp_obj_new_tuple(4, box_tuple));
        mp_obj_list_append(list, dict);
    }

    return list;
}
static MP_DEFINE_CONST_FUN_OBJ_2_CXX(qr_reader_detect_obj, qr_reader_detect);

static const mp_rom_map_elem_t qr_reader_locals_dict_table[] = {
    { MP_ROM_QSTR(MP_QSTR_run), MP_ROM_PTR(&qr_reader_detect_obj) },
    { MP_ROM_QSTR(MP_QSTR___del__), MP_ROM_PTR(&qr_reader_del_obj) },
};
static MP_DEFINE_CONST_DICT(qr_reader_locals_dict, qr_reader_locals_dict_table);

static void print(const mp_print_t *print, mp_obj_t self_in, mp_print_kind_t kind) {
    mp_printf(print, "QR Reader object");
}

} // namespace mp_esp_dl::QRReader

MP_DEFINE_CONST_OBJ_TYPE(
    mp_qr_reader_type,
    MP_QSTR_QRReader,
    MP_TYPE_FLAG_NONE,
    make_new, (const void *)mp_esp_dl::QRReader::qr_reader_make_new,
    print, (const void *)mp_esp_dl::QRReader::print,
    attr, (const void *)mp_esp_dl::QRReader::qr_reader_attr,
    locals_dict, &mp_esp_dl::QRReader::qr_reader_locals_dict
);

#endif // MP_DL_QR_READER_ENABLED
