#include "mp_esp_dl.hpp"
#include "freertos/idf_additions.h"
#include "color_detect.hpp"
#include <array>

#if MP_DL_COLOR_DETECTOR_ENABLED

namespace mp_esp_dl::ColorDetector {

struct MP_ColorDetector : public MP_DetectorBase<ColorDetect> {
};

static mp_obj_t color_detector_make_new(const mp_obj_type_t *type, size_t n_args, size_t n_kw, const mp_obj_t *args) {
    enum { ARG_img_width, ARG_img_height, ARG_pixel_format };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_width, MP_ARG_INT, {.u_int = 224} },
        { MP_QSTR_height, MP_ARG_INT, {.u_int = 224} },
        { MP_QSTR_pixel_format, MP_ARG_INT, {.u_int = dl::image::DL_IMAGE_PIX_TYPE_RGB888} },
    };

    mp_arg_val_t parsed_args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all_kw_array(n_args, n_kw, args, MP_ARRAY_SIZE(allowed_args), allowed_args, parsed_args);

    MP_ColorDetector *self = mp_esp_dl::make_new<MP_ColorDetector, ColorDetect>(
        &mp_color_detector_type,
        parsed_args[ARG_img_width].u_int,
        parsed_args[ARG_img_height].u_int,
        static_cast<dl::image::pix_type_t>(parsed_args[ARG_pixel_format].u_int),
        static_cast<uint16_t>(parsed_args[ARG_img_width].u_int),
        static_cast<uint16_t>(parsed_args[ARG_img_height].u_int));

    return MP_OBJ_FROM_PTR(self);
}

static mp_obj_t color_detector_del(mp_obj_t self_in) {
    MP_ColorDetector *self = static_cast<MP_ColorDetector *>(MP_OBJ_TO_PTR(self_in));
    self->model = nullptr;
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1_CXX(color_detector_del_obj, color_detector_del);

static mp_obj_t color_detector_register_color(size_t n_args, const mp_obj_t *args) {
    MP_ColorDetector *self = static_cast<MP_ColorDetector *>(MP_OBJ_TO_PTR(args[0]));

    mp_obj_t *hsv_min_items;
    size_t hsv_min_len;
    mp_obj_get_array(args[1], &hsv_min_len, &hsv_min_items);
    if (hsv_min_len != 3) {
        mp_raise_ValueError(MP_ERROR_TEXT("hsv_min must have 3 elements"));
    }
    std::array<uint8_t, 3> hsv_min;
    for (size_t i = 0; i < 3; i++) {
        hsv_min[i] = static_cast<uint8_t>(mp_obj_get_int(hsv_min_items[i]));
    }

    mp_obj_t *hsv_max_items;
    size_t hsv_max_len;
    mp_obj_get_array(args[2], &hsv_max_len, &hsv_max_items);
    if (hsv_max_len != 3) {
        mp_raise_ValueError(MP_ERROR_TEXT("hsv_max must have 3 elements"));
    }
    std::array<uint8_t, 3> hsv_max;
    for (size_t i = 0; i < 3; i++) {
        hsv_max[i] = static_cast<uint8_t>(mp_obj_get_int(hsv_max_items[i]));
    }

    const char *name = mp_obj_str_get_str(args[3]);
    int area_thr = (n_args > 4) ? mp_obj_get_int(args[4]) : 256;

    self->model->register_color(hsv_min, hsv_max, std::string(name), area_thr);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN_CXX(color_detector_register_color_obj, 4, 5, color_detector_register_color);

static mp_obj_t color_detector_delete_color_by_index(mp_obj_t self_in, mp_obj_t index_obj) {
    MP_ColorDetector *self = static_cast<MP_ColorDetector *>(MP_OBJ_TO_PTR(self_in));
    self->model->delete_color(mp_obj_get_int(index_obj));
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_2_CXX(color_detector_delete_color_by_index_obj, color_detector_delete_color_by_index);

static mp_obj_t color_detector_delete_color_by_name(mp_obj_t self_in, mp_obj_t name_obj) {
    MP_ColorDetector *self = static_cast<MP_ColorDetector *>(MP_OBJ_TO_PTR(self_in));
    self->model->delete_color(std::string(mp_obj_str_get_str(name_obj)));
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_2_CXX(color_detector_delete_color_by_name_obj, color_detector_delete_color_by_name);

static mp_obj_t color_detector_enable_morphology(size_t n_args, const mp_obj_t *args) {
    MP_ColorDetector *self = static_cast<MP_ColorDetector *>(MP_OBJ_TO_PTR(args[0]));
    int kernel_size = (n_args > 1) ? mp_obj_get_int(args[1]) : 5;
    self->model->enable_morphology(kernel_size);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN_CXX(color_detector_enable_morphology_obj, 1, 2, color_detector_enable_morphology);

static mp_obj_t color_detector_get_color_name(mp_obj_t self_in, mp_obj_t index_obj) {
    MP_ColorDetector *self = static_cast<MP_ColorDetector *>(MP_OBJ_TO_PTR(self_in));
    std::string name = self->model->get_color_name(mp_obj_get_int(index_obj));
    return mp_obj_new_str(name.c_str(), name.length());
}
static MP_DEFINE_CONST_FUN_OBJ_2_CXX(color_detector_get_color_name_obj, color_detector_get_color_name);

static mp_obj_t color_detector_run(mp_obj_t self_in, mp_obj_t framebuffer_obj) {
    MP_ColorDetector *self = mp_esp_dl::get_and_validate_framebuffer<MP_ColorDetector>(self_in, framebuffer_obj);

    auto &detect_results = self->model->run(self->img);
    if (detect_results.size() == 0) {
        return mp_const_none;
    }

    mp_obj_t list = mp_obj_new_list(0, NULL);
    for (const auto &res : detect_results) {
        mp_obj_t dict = mp_obj_new_dict(2);
        mp_obj_dict_store(dict, mp_obj_new_str_from_cstr("category"), mp_obj_new_int(res.category));
        mp_obj_dict_store(dict, mp_obj_new_str_from_cstr("box"), make_box_tuple(res.box));
        mp_obj_list_append(list, dict);
    }
    return list;
}
static MP_DEFINE_CONST_FUN_OBJ_2_CXX(color_detector_run_obj, color_detector_run);

static void color_detector_attr(mp_obj_t self_in, qstr attr, mp_obj_t *dest) {
    mp_esp_dl::espdl_obj_property<MP_ColorDetector>(self_in, attr, dest);
}

static const mp_rom_map_elem_t color_detector_locals_dict_table[] = {
    { MP_ROM_QSTR(MP_QSTR___del__), MP_ROM_PTR(&color_detector_del_obj) },
    { MP_ROM_QSTR(MP_QSTR_register_color), MP_ROM_PTR(&color_detector_register_color_obj) },
    { MP_ROM_QSTR(MP_QSTR_delete_color_by_index), MP_ROM_PTR(&color_detector_delete_color_by_index_obj) },
    { MP_ROM_QSTR(MP_QSTR_delete_color_by_name), MP_ROM_PTR(&color_detector_delete_color_by_name_obj) },
    { MP_ROM_QSTR(MP_QSTR_enable_morphology), MP_ROM_PTR(&color_detector_enable_morphology_obj) },
    { MP_ROM_QSTR(MP_QSTR_get_color_name), MP_ROM_PTR(&color_detector_get_color_name_obj) },
    { MP_ROM_QSTR(MP_QSTR_run), MP_ROM_PTR(&color_detector_run_obj) },
};
static MP_DEFINE_CONST_DICT(color_detector_locals_dict, color_detector_locals_dict_table);

static void print(const mp_print_t *print, mp_obj_t self_in, mp_print_kind_t kind) {
    mp_printf(print, "Color detector object");
}

} // namespace mp_esp_dl::ColorDetector

MP_DEFINE_CONST_OBJ_TYPE(
    mp_color_detector_type,
    MP_QSTR_ColorDetector,
    MP_TYPE_FLAG_NONE,
    make_new, (const void *)mp_esp_dl::ColorDetector::color_detector_make_new,
    print, (const void *)mp_esp_dl::ColorDetector::print,
    attr, (const void *)mp_esp_dl::ColorDetector::color_detector_attr,
    locals_dict, &mp_esp_dl::ColorDetector::color_detector_locals_dict
);

#endif // MP_DL_COLOR_DETECTOR_ENABLED
