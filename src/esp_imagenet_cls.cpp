#include "mp_esp_dl.hpp"
#include "freertos/idf_additions.h"
#include "imagenet_cls.hpp"

#if MP_DL_IMAGENET_CLS_ENABLED

namespace mp_esp_dl::imagenet {

struct MP_ImageNetCls : public MP_DetectorBase<ImageNetCls> {
};

static mp_obj_t image_net_make_new(const mp_obj_type_t *type, size_t n_args, size_t n_kw, const mp_obj_t *args) {
    enum { ARG_img_width, ARG_img_height, ARG_pixel_format, ARG_model, ARG_lazy_load, ARG_topk, ARG_score_thr };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_width, MP_ARG_INT, {.u_int = 224} },
        { MP_QSTR_height, MP_ARG_INT, {.u_int = 224} },
        { MP_QSTR_pixel_format, MP_ARG_INT, {.u_int = dl::image::DL_IMAGE_PIX_TYPE_RGB888} },
        { MP_QSTR_model, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_lazy_load, MP_ARG_KW_ONLY | MP_ARG_BOOL, {.u_bool = false} },
        { MP_QSTR_topk, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = imagenet_cls::MobileNetV2::default_topk} },
        { MP_QSTR_score_thr, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
    };

    mp_arg_val_t parsed_args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all_kw_array(n_args, n_kw, args, MP_ARRAY_SIZE(allowed_args), allowed_args, parsed_args);

    int width = parsed_args[ARG_img_width].u_int;
    int height = parsed_args[ARG_img_height].u_int;
    auto pix_type = static_cast<dl::image::pix_type_t>(parsed_args[ARG_pixel_format].u_int);
    bool lazy_load = parsed_args[ARG_lazy_load].u_bool;
    int topk = parsed_args[ARG_topk].u_int;
    float score_thr = parsed_args[ARG_score_thr].u_obj != mp_const_none
        ? mp_obj_get_float(parsed_args[ARG_score_thr].u_obj)
        : imagenet_cls::MobileNetV2::default_score_thr;

    MP_ImageNetCls *self = nullptr;
    mp_obj_t model_obj = parsed_args[ARG_model].u_obj;
    if (mp_obj_is_str(model_obj)) {
        const char *model_path = mp_obj_str_get_str(model_obj);
        if (!lazy_load) {
            validate_vfs_model_path(model_path);
        }
        self = mp_esp_dl::make_new<MP_ImageNetCls, ImageNetCls>(
            &mp_image_net_type, width, height, pix_type,
            model_path, topk, score_thr, lazy_load);
    } else {
        int model_id = (model_obj == mp_const_none) ? CONFIG_DEFAULT_IMAGENET_CLS_MODEL : mp_obj_get_int(model_obj);
        self = mp_esp_dl::make_new<MP_ImageNetCls, ImageNetCls>(
            &mp_image_net_type, width, height, pix_type,
            static_cast<ImageNetCls::model_type_t>(model_id), lazy_load);
        self->model->set_topk(topk);
        self->model->set_score_thr(score_thr);
    }
    return MP_OBJ_FROM_PTR(self);
}

static mp_obj_t image_net_del(mp_obj_t self_in) {
    MP_ImageNetCls *self = static_cast<MP_ImageNetCls *>(MP_OBJ_TO_PTR(self_in));
    self->model = nullptr;
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1_CXX(image_net_del_obj, image_net_del);

static void image_net_attr(mp_obj_t self_in, qstr attr, mp_obj_t *dest) {
    MP_ImageNetCls *self = static_cast<MP_ImageNetCls *>(MP_OBJ_TO_PTR(self_in));
    if (dest[0] == MP_OBJ_NULL) {
        if (attr == MP_QSTR_topk) {
            dest[0] = mp_obj_new_int(self->model->get_topk());
            return;
        }
        if (attr == MP_QSTR_score_thr) {
            dest[0] = mp_obj_new_float(self->model->get_score_thr());
            return;
        }
    } else if (dest[1] != MP_OBJ_NULL) {
        if (attr == MP_QSTR_topk) {
            self->model->set_topk(mp_obj_get_int(dest[1]));
            dest[0] = MP_OBJ_NULL;
            return;
        }
        if (attr == MP_QSTR_score_thr) {
            self->model->set_score_thr(mp_obj_get_float(dest[1]));
            dest[0] = MP_OBJ_NULL;
            return;
        }
    }
    mp_esp_dl::espdl_obj_property<MP_ImageNetCls>(self_in, attr, dest);
}

static mp_obj_t image_net_classify(mp_obj_t self_in, mp_obj_t framebuffer_obj) {
    MP_ImageNetCls *self = mp_esp_dl::get_and_validate_framebuffer<MP_ImageNetCls>(self_in, framebuffer_obj);

    auto &classify_results = self->model->run(self->img);
    if (classify_results.size() == 0) {
        return mp_const_none;
    }

    mp_obj_t list = mp_obj_new_list(0, NULL);
    for (const auto &res : classify_results) {
        mp_obj_list_append(list, mp_obj_new_str_from_cstr(res.cat_name));
        mp_obj_list_append(list, mp_obj_new_float(res.score));
    }
    return list;
}
static MP_DEFINE_CONST_FUN_OBJ_2_CXX(image_net_classify_obj, image_net_classify);

static const mp_rom_map_elem_t image_net_locals_dict_table[] = {
    { MP_ROM_QSTR(MP_QSTR_run), MP_ROM_PTR(&image_net_classify_obj) },
    { MP_ROM_QSTR(MP_QSTR___del__), MP_ROM_PTR(&image_net_del_obj) },
};
static MP_DEFINE_CONST_DICT(image_net_locals_dict, image_net_locals_dict_table);

static void print(const mp_print_t *print, mp_obj_t self_in, mp_print_kind_t kind) {
    mp_printf(print, "Imagenet classifier object");
}

} // namespace mp_esp_dl::imagenet

MP_DEFINE_CONST_OBJ_TYPE(
    mp_image_net_type,
    MP_QSTR_ImageNet,
    MP_TYPE_FLAG_NONE,
    make_new, (const void *)mp_esp_dl::imagenet::image_net_make_new,
    print, (const void *)mp_esp_dl::imagenet::print,
    attr, (const void *)mp_esp_dl::imagenet::image_net_attr,
    locals_dict, &mp_esp_dl::imagenet::image_net_locals_dict
);

#endif // MP_DL_IMAGENET_CLS_ENABLED
