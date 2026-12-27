#include "mp_esp_dl.hpp"
#include "freertos/idf_additions.h"
#include "hand_detect.hpp"
#include "hand_gesture_recognition.hpp"

#if MP_DL_HAND_GESTURE_ENABLED

namespace mp_esp_dl::HandGesture {

struct MP_HandGestureRecognizer : public MP_DetectorBase<HandDetect> {
    std::shared_ptr<HandGestureRecognizer> recognizer = nullptr;
};

static mp_obj_t hand_gesture_make_new(const mp_obj_type_t *type, size_t n_args, size_t n_kw, const mp_obj_t *args) {
    enum { ARG_img_width, ARG_img_height, ARG_pixel_format, ARG_det_model, ARG_cls_model, ARG_lazy_load, ARG_score_thr, ARG_nms_thr };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_width, MP_ARG_INT, {.u_int = 320} },
        { MP_QSTR_height, MP_ARG_INT, {.u_int = 240} },
        { MP_QSTR_pixel_format, MP_ARG_INT, {.u_int = dl::image::DL_IMAGE_PIX_TYPE_RGB888} },
        { MP_QSTR_det_model, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_cls_model, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_lazy_load, MP_ARG_KW_ONLY | MP_ARG_BOOL, {.u_bool = false} },
        { MP_QSTR_score_thr, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_nms_thr, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
    };

    mp_arg_val_t parsed_args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all_kw_array(n_args, n_kw, args, MP_ARRAY_SIZE(allowed_args), allowed_args, parsed_args);

    int width = parsed_args[ARG_img_width].u_int;
    int height = parsed_args[ARG_img_height].u_int;
    auto pix_type = static_cast<dl::image::pix_type_t>(parsed_args[ARG_pixel_format].u_int);
    bool lazy_load = parsed_args[ARG_lazy_load].u_bool;
    float score_thr = parsed_args[ARG_score_thr].u_obj != mp_const_none
        ? mp_obj_get_float(parsed_args[ARG_score_thr].u_obj)
        : hand_detect::ESPDet::default_score_thr;
    float nms_thr = parsed_args[ARG_nms_thr].u_obj != mp_const_none
        ? mp_obj_get_float(parsed_args[ARG_nms_thr].u_obj)
        : hand_detect::ESPDet::default_nms_thr;

    MP_HandGestureRecognizer *self = nullptr;
    mp_obj_t det_obj = parsed_args[ARG_det_model].u_obj;
    if (mp_obj_is_str(det_obj)) {
        const char *det_path = mp_obj_str_get_str(det_obj);
        if (!lazy_load) {
            validate_vfs_model_path(det_path);
        }
        self = mp_esp_dl::make_new<MP_HandGestureRecognizer, HandDetect>(
            &mp_hand_gesture_type, width, height, pix_type,
            det_path, score_thr, nms_thr, lazy_load);
    } else {
        int model_id = (det_obj == mp_const_none) ? CONFIG_DEFAULT_HAND_DETECT_MODEL : mp_obj_get_int(det_obj);
        self = mp_esp_dl::make_new<MP_HandGestureRecognizer, HandDetect>(
            &mp_hand_gesture_type, width, height, pix_type,
            static_cast<HandDetect::model_type_t>(model_id), lazy_load);
        self->model->set_score_thr(score_thr);
        self->model->set_nms_thr(nms_thr);
    }

    mp_obj_t cls_obj = parsed_args[ARG_cls_model].u_obj;
    if (mp_obj_is_str(cls_obj)) {
        const char *cls_path = mp_obj_str_get_str(cls_obj);
        if (!lazy_load) {
            validate_vfs_model_path(cls_path);
        }
        self->recognizer = std::make_shared<HandGestureRecognizer>(cls_path, lazy_load);
    } else {
        int cls_id = (cls_obj == mp_const_none) ? CONFIG_DEFAULT_HAND_GESTURE_CLS_MODEL : mp_obj_get_int(cls_obj);
        self->recognizer = std::make_shared<HandGestureRecognizer>(static_cast<HandGestureCls::model_type_t>(cls_id));
    }

    if (!self->recognizer) {
        mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("Failed to create hand gesture recognizer instance"));
    }

    return MP_OBJ_FROM_PTR(self);
}

static mp_obj_t hand_gesture_del(mp_obj_t self_in) {
    MP_HandGestureRecognizer *self = static_cast<MP_HandGestureRecognizer *>(MP_OBJ_TO_PTR(self_in));
    self->model = nullptr;
    self->recognizer = nullptr;
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1_CXX(hand_gesture_del_obj, hand_gesture_del);

static void hand_gesture_attr(mp_obj_t self_in, qstr attr, mp_obj_t *dest) {
    mp_esp_dl::espdl_detect_attr<MP_HandGestureRecognizer>(self_in, attr, dest);
}

static mp_obj_t hand_gesture_run(mp_obj_t self_in, mp_obj_t framebuffer_obj) {
    MP_HandGestureRecognizer *self = mp_esp_dl::get_and_validate_framebuffer<MP_HandGestureRecognizer>(self_in, framebuffer_obj);

    auto &detect_results = self->model->run(self->img);
    if (detect_results.empty()) {
        return mp_const_none;
    }

    mp_obj_t list = mp_obj_new_list(0, NULL);
    for (const auto &res : detect_results) {
        mp_obj_t dict = mp_obj_new_dict(3);
        mp_obj_dict_store(dict, mp_obj_new_str_from_cstr("score"), mp_obj_new_float(res.score));
        mp_obj_dict_store(dict, mp_obj_new_str_from_cstr("box"), make_box_tuple(res.box));

        auto gesture_res = self->recognizer->recognize_one(self->img, res.box);
        if (!gesture_res.empty() && gesture_res[0].cat_name) {
            mp_obj_t gdict = mp_obj_new_dict(2);
            mp_obj_dict_store(gdict, mp_obj_new_str_from_cstr("name"), mp_obj_new_str_from_cstr(gesture_res[0].cat_name));
            mp_obj_dict_store(gdict, mp_obj_new_str_from_cstr("score"), mp_obj_new_float(gesture_res[0].score));
            mp_obj_dict_store(dict, mp_obj_new_str_from_cstr("gesture"), gdict);
        } else {
            mp_obj_dict_store(dict, mp_obj_new_str_from_cstr("gesture"), mp_const_none);
        }
        mp_obj_list_append(list, dict);
    }
    return list;
}
static MP_DEFINE_CONST_FUN_OBJ_2_CXX(hand_gesture_run_obj, hand_gesture_run);

static const mp_rom_map_elem_t hand_gesture_locals_dict_table[] = {
    { MP_ROM_QSTR(MP_QSTR_run), MP_ROM_PTR(&hand_gesture_run_obj) },
    { MP_ROM_QSTR(MP_QSTR___del__), MP_ROM_PTR(&hand_gesture_del_obj) },
};
static MP_DEFINE_CONST_DICT(hand_gesture_locals_dict, hand_gesture_locals_dict_table);

static void print(const mp_print_t *print, mp_obj_t self_in, mp_print_kind_t kind) {
    mp_printf(print, "Hand gesture recognizer object");
}

} // namespace mp_esp_dl::HandGesture

MP_DEFINE_CONST_OBJ_TYPE(
    mp_hand_gesture_type,
    MP_QSTR_HandGestureRecognizer,
    MP_TYPE_FLAG_NONE,
    make_new, (const void *)mp_esp_dl::HandGesture::hand_gesture_make_new,
    print, (const void *)mp_esp_dl::HandGesture::print,
    attr, (const void *)mp_esp_dl::HandGesture::hand_gesture_attr,
    locals_dict, &mp_esp_dl::HandGesture::hand_gesture_locals_dict
);

#endif // MP_DL_HAND_GESTURE_ENABLED
