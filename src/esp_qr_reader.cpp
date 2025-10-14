#include "mp_esp_dl.hpp"
#include "freertos/idf_additions.h"
#include "quirc.h"
#include <cstring>

namespace mp_esp_dl::QRReader {

// Object
struct MP_QRReader {
    mp_obj_base_t base;
    dl::image::img_t img;
    struct quirc *qr_context;
    uint8_t *grayscale_buffer;
    bool rgb565_big_endian;
};

// Helper function to convert RGB888 to grayscale
static void rgb888_to_grayscale(const uint8_t *rgb, uint8_t *gray, int width, int height) {
    for (int i = 0; i < width * height; i++) {
        // Standard grayscale conversion: Y = 0.299*R + 0.587*G + 0.114*B
        gray[i] = (uint8_t)(0.299f * rgb[i*3] + 0.587f * rgb[i*3+1] + 0.114f * rgb[i*3+2]);
    }
}

// Helper function to convert RGB565 to grayscale
static void rgb565_to_grayscale(const uint8_t *rgb565, uint8_t *gray, int width, int height, bool big_endian = false) {
    const uint16_t *pixels = (const uint16_t *)rgb565;
    for (int i = 0; i < width * height; i++) {
        uint16_t pixel = pixels[i];
        uint8_t r, g, b;
        
        if (big_endian) {
            // Big-endian RGB565: RRRRR-GGG GGG-BBBBB (stored as bytes: RRR-RRGGGG, GBBBBB)
            r = pixel & 0xF8;  // Top 5 bits are R
            g = ((pixel & 0x7) << 5) | ((pixel & 0xE000) >> 11);  // Middle 6 bits are G
            b = (pixel & 0x1F00) >> 5;  // Bottom 5 bits are B
        } else {
            // Little-endian RGB565: GGGBBBBB RRRRRGGG
            r = (pixel & 0xF800) >> 8;  // Extract R and scale down from bit 11-15 to 3-7
            g = (pixel & 0x7E0) >> 3;   // Extract G and scale down from bit 5-10 to 2-7  
            b = (pixel & 0x1F) << 3;    // Extract B and scale up from bit 0-4 to 3-7
        }
        
        // Convert to grayscale using standard luminance formula
        gray[i] = (uint8_t)(0.299f * r + 0.587f * g + 0.114f * b);
    }
}

// Helper function to convert image to grayscale if needed
static uint8_t* get_grayscale_data(MP_QRReader *self) {
    if (self->img.pix_type == dl::image::DL_IMAGE_PIX_TYPE_GRAY) {
        // Already grayscale, return directly
        return static_cast<uint8_t*>(self->img.data);
    } else {
        // Convert to grayscale
        if (!self->grayscale_buffer) {
            self->grayscale_buffer = (uint8_t*)malloc(self->img.width * self->img.height);
            if (!self->grayscale_buffer) {
                mp_raise_msg(&mp_type_MemoryError, MP_ERROR_TEXT("Failed to allocate grayscale buffer"));
            }
        }
        
        if (self->img.pix_type == dl::image::DL_IMAGE_PIX_TYPE_RGB888) {
            rgb888_to_grayscale(static_cast<const uint8_t*>(self->img.data), self->grayscale_buffer, self->img.width, self->img.height);
        } else if (self->img.pix_type == dl::image::DL_IMAGE_PIX_TYPE_RGB565) {
            rgb565_to_grayscale(static_cast<const uint8_t*>(self->img.data), self->grayscale_buffer, self->img.width, self->img.height, self->rgb565_big_endian);
        } else {
            mp_raise_ValueError(MP_ERROR_TEXT("Unsupported pixel format for QR detection"));
        }
        
        return self->grayscale_buffer;
    }
}

// Constructor
static mp_obj_t qr_reader_make_new(const mp_obj_type_t *type, size_t n_args, size_t n_kw, const mp_obj_t *args) {
    enum { ARG_img_width, ARG_img_height, ARG_pixel_format, ARG_rgb565_big_endian };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_width, MP_ARG_INT, {.u_int = 320} },
        { MP_QSTR_height, MP_ARG_INT, {.u_int = 240} },
        { MP_QSTR_pixel_format, MP_ARG_INT, {.u_int = dl::image::DL_IMAGE_PIX_TYPE_RGB888} },
        { MP_QSTR_rgb565_big_endian, MP_ARG_BOOL, {.u_bool = true} },
    };

    mp_arg_val_t parsed_args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all_kw_array(n_args, n_kw, args, MP_ARRAY_SIZE(allowed_args), allowed_args, parsed_args);

    MP_QRReader *self = mp_obj_malloc_with_finaliser(MP_QRReader, type);
    
    // Initialize quirc context
    self->qr_context = quirc_new();
    if (!self->qr_context) {
        mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("Failed to create QR context"));
    }
    
    // Set up image dimensions and settings
    self->img.width = parsed_args[ARG_img_width].u_int;
    self->img.height = parsed_args[ARG_img_height].u_int;
    self->img.pix_type = static_cast<dl::image::pix_type_t>(parsed_args[ARG_pixel_format].u_int);
    self->img.data = nullptr;
    self->grayscale_buffer = nullptr;
    self->rgb565_big_endian = parsed_args[ARG_rgb565_big_endian].u_bool;
    
    // Configure quirc for the image size
    if (quirc_resize(self->qr_context, self->img.width, self->img.height) < 0) {
        quirc_destroy(self->qr_context);
        mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("Failed to resize QR context"));
    }

    return MP_OBJ_FROM_PTR(self);
}

// Destructor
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

// Get and set methods
static void qr_reader_attr(mp_obj_t self_in, qstr attr, mp_obj_t *dest){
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
            case MP_QSTR_width:
                self->img.width = mp_obj_get_int(dest[1]);
                if (quirc_resize(self->qr_context, self->img.width, self->img.height) < 0) {
                    mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("Failed to resize QR context"));
                }
                break;
            case MP_QSTR_height:
                self->img.height = mp_obj_get_int(dest[1]);
                if (quirc_resize(self->qr_context, self->img.width, self->img.height) < 0) {
                    mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("Failed to resize QR context"));
                }
                break;
            case MP_QSTR_pixel_format:
                self->img.pix_type = static_cast<dl::image::pix_type_t>(mp_obj_get_int(dest[1]));
                break;
            case MP_QSTR_rgb565_big_endian:
                self->rgb565_big_endian = mp_obj_is_true(dest[1]);
                break;
            default:
                return;
        }
        dest[0] = MP_OBJ_NULL;
    }
}

// Detect method
static mp_obj_t qr_reader_detect(mp_obj_t self_in, mp_obj_t framebuffer_obj) {
    MP_QRReader *self = static_cast<MP_QRReader *>(MP_OBJ_TO_PTR(self_in));

    // Validate the framebuffer
    mp_buffer_info_t bufinfo;
    mp_get_buffer_raise(framebuffer_obj, &bufinfo, MP_BUFFER_READ);

    size_t expected_size = dl::image::get_img_byte_size(self->img);
    if (bufinfo.len != expected_size) {
        mp_raise_ValueError(MP_ERROR_TEXT("Frame buffer size does not match the image size with the selected pixel format."));
    }

    self->img.data = bufinfo.buf;

    // Get grayscale data
    uint8_t *gray_data = get_grayscale_data(self);
    
    // Get quirc buffer and copy grayscale data
    uint8_t *quirc_buffer = quirc_begin(self->qr_context, nullptr, nullptr);
    if (!quirc_buffer) {
        mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("Failed to get quirc buffer"));
    }
    
    memcpy(quirc_buffer, gray_data, self->img.width * self->img.height);
    
    // End quirc processing
    quirc_end(self->qr_context);
    
    // Get number of detected QR codes
    int num_codes = quirc_count(self->qr_context);
    
    if (num_codes == 0) {
        return mp_const_none;
    }

    mp_obj_t list = mp_obj_new_list(0, NULL);
    
    for (int i = 0; i < num_codes; i++) {
        struct quirc_code code;
        struct quirc_data data;
        
        quirc_extract(self->qr_context, i, &code);
        
        quirc_decode_error_t err = quirc_decode(&code, &data);
        if (err) {
            // Skip invalid codes
            continue;
        }
        
        mp_obj_t dict = mp_obj_new_dict(5);

        // Add payload data
        mp_obj_dict_store(dict, mp_obj_new_str_from_cstr("data"), 
                         mp_obj_new_str((const char*)data.payload, data.payload_len));

        // Add version
        mp_obj_dict_store(dict, mp_obj_new_str_from_cstr("version"), 
                         mp_obj_new_int(data.version));

        // Add error correction level
        const char* ecc_level;
        switch (data.ecc_level) {
            case QUIRC_ECC_LEVEL_L: ecc_level = "L"; break;
            case QUIRC_ECC_LEVEL_M: ecc_level = "M"; break;
            case QUIRC_ECC_LEVEL_Q: ecc_level = "Q"; break;
            case QUIRC_ECC_LEVEL_H: ecc_level = "H"; break;
            default: ecc_level = "Unknown"; break;
        }
        mp_obj_dict_store(dict, mp_obj_new_str_from_cstr("ecc_level"), 
                         mp_obj_new_str_from_cstr(ecc_level));

        // Add corner points
        mp_obj_t corners[4];
        int min_x = code.corners[0].x, min_y = code.corners[0].y;
        int max_x = code.corners[0].x, max_y = code.corners[0].y;
        for (int j = 0; j < 4; j++) {
            mp_obj_t corner[2];
            int cx = code.corners[j].x;
            int cy = code.corners[j].y;
            corner[0] = mp_obj_new_int(cx);
            corner[1] = mp_obj_new_int(cy);
            corners[j] = mp_obj_new_tuple(2, corner);
            if (cx < min_x) min_x = cx;
            if (cy < min_y) min_y = cy;
            if (cx > max_x) max_x = cx;
            if (cy > max_y) max_y = cy;
        }
        mp_obj_dict_store(dict, mp_obj_new_str_from_cstr("corners"), 
                         mp_obj_new_tuple(4, corners));

        // Compute and store bounding box as tuple (x_min, y_min, x_max, y_max)
        mp_obj_t box_tuple[4];
        box_tuple[0] = mp_obj_new_int(min_x);
        box_tuple[1] = mp_obj_new_int(min_y);
        box_tuple[2] = mp_obj_new_int(max_x);
        box_tuple[3] = mp_obj_new_int(max_y);
        mp_obj_dict_store(dict, mp_obj_new_str_from_cstr("box"), mp_obj_new_tuple(4, box_tuple));
        
        mp_obj_list_append(list, dict);
    }
    
    return list;
}
static MP_DEFINE_CONST_FUN_OBJ_2_CXX(qr_reader_detect_obj, qr_reader_detect);

// Local dict
static const mp_rom_map_elem_t qr_reader_locals_dict_table[] = {
    { MP_ROM_QSTR(MP_QSTR_run), MP_ROM_PTR(&qr_reader_detect_obj) },
    { MP_ROM_QSTR(MP_QSTR___del__), MP_ROM_PTR(&qr_reader_del_obj) },
};
static MP_DEFINE_CONST_DICT(qr_reader_locals_dict, qr_reader_locals_dict_table);

// Print
static void print(const mp_print_t *print, mp_obj_t self_in, mp_print_kind_t kind) {
    mp_printf(print, "QR Reader object");
}

} //namespace

// Type
MP_DEFINE_CONST_OBJ_TYPE(
    mp_qr_reader_type,
    MP_QSTR_QRReader,
    MP_TYPE_FLAG_NONE,
    make_new, (const void *)mp_esp_dl::QRReader::qr_reader_make_new,
    print, (const void *)mp_esp_dl::QRReader::print,
    attr, (const void *)mp_esp_dl::QRReader::qr_reader_attr,
    locals_dict, &mp_esp_dl::QRReader::qr_reader_locals_dict
);
