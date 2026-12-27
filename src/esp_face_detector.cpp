#include "mp_esp_dl.hpp"
#include "freertos/idf_additions.h"
#include "human_face_detect.hpp"

#if MP_DL_FACE_DETECTOR_ENABLED

namespace mp_esp_dl::FaceDetector {

struct MP_FaceDetector : public MP_DetectorBase<HumanFaceDetect> {
    bool return_features;
};

static mp_obj_t face_detector_make_new(const mp_obj_type_t *type, size_t n_args, size_t n_kw, const mp_obj_t *args) {
    enum { ARG_img_width, ARG_img_height, ARG_pixel_format, ARG_return_features, ARG_model, ARG_mnp_model, ARG_lazy_load, ARG_score_thr, ARG_nms_thr };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_width, MP_ARG_INT, {.u_int = 320} },
        { MP_QSTR_height, MP_ARG_INT, {.u_int = 240} },
        { MP_QSTR_pixel_format, MP_ARG_INT, {.u_int = dl::image::DL_IMAGE_PIX_TYPE_RGB888} },
        { MP_QSTR_features, MP_ARG_KW_ONLY | MP_ARG_BOOL, {.u_bool = true} },
        { MP_QSTR_model, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_mnp_model, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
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
    mp_obj_t model_obj = parsed_args[ARG_model].u_obj;
    mp_obj_t mnp_obj = parsed_args[ARG_mnp_model].u_obj;

    MP_FaceDetector *self = nullptr;
    if (mp_obj_is_str(model_obj)) {
        const char *model_path = mp_obj_str_get_str(model_obj);
        if (!lazy_load) {
            validate_vfs_model_path(model_path);
        }
        if (mp_obj_is_str(mnp_obj)) {
            const char *mnp_path = mp_obj_str_get_str(mnp_obj);
            if (!lazy_load) {
                validate_vfs_model_path(mnp_path);
            }
            float score_thr = parsed_args[ARG_score_thr].u_obj != mp_const_none
                ? mp_obj_get_float(parsed_args[ARG_score_thr].u_obj)
                : human_face_detect::MSR::default_score_thr;
            float nms_thr = parsed_args[ARG_nms_thr].u_obj != mp_const_none
                ? mp_obj_get_float(parsed_args[ARG_nms_thr].u_obj)
                : human_face_detect::MSR::default_nms_thr;
            self = mp_esp_dl::make_new<MP_FaceDetector, HumanFaceDetect>(
                &mp_face_detector_type, width, height, pix_type,
                model_path, mnp_path, score_thr, nms_thr, score_thr, nms_thr, lazy_load);
        } else {
            float score_thr = parsed_args[ARG_score_thr].u_obj != mp_const_none
                ? mp_obj_get_float(parsed_args[ARG_score_thr].u_obj)
                : human_face_detect::ESPDet::default_score_thr;
            float nms_thr = parsed_args[ARG_nms_thr].u_obj != mp_const_none
                ? mp_obj_get_float(parsed_args[ARG_nms_thr].u_obj)
                : human_face_detect::ESPDet::default_nms_thr;
            self = mp_esp_dl::make_new<MP_FaceDetector, HumanFaceDetect>(
                &mp_face_detector_type, width, height, pix_type,
                model_path, score_thr, nms_thr, lazy_load);
        }
    } else {
        int model_id = (model_obj == mp_const_none) ? CONFIG_DEFAULT_HUMAN_FACE_DETECT_MODEL : mp_obj_get_int(model_obj);
        self = mp_esp_dl::make_new<MP_FaceDetector, HumanFaceDetect>(
            &mp_face_detector_type, width, height, pix_type,
            static_cast<HumanFaceDetect::model_type_t>(model_id), lazy_load);
        if (parsed_args[ARG_score_thr].u_obj != mp_const_none) {
            self->model->set_score_thr(mp_obj_get_float(parsed_args[ARG_score_thr].u_obj));
        }
        if (parsed_args[ARG_nms_thr].u_obj != mp_const_none) {
            self->model->set_nms_thr(mp_obj_get_float(parsed_args[ARG_nms_thr].u_obj));
        }
    }

    self->return_features = parsed_args[ARG_return_features].u_bool;
    return MP_OBJ_FROM_PTR(self);
}

static mp_obj_t face_detector_del(mp_obj_t self_in) {
    MP_FaceDetector *self = static_cast<MP_FaceDetector *>(MP_OBJ_TO_PTR(self_in));
    self->model = nullptr;
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1_CXX(face_detector_del_obj, face_detector_del);

static void face_detector_attr(mp_obj_t self_in, qstr attr, mp_obj_t *dest) {
    mp_esp_dl::espdl_detect_attr<MP_FaceDetector>(self_in, attr, dest);
}

static mp_obj_t face_detector_detect(mp_obj_t self_in, mp_obj_t framebuffer_obj) {
    MP_FaceDetector *self = mp_esp_dl::get_and_validate_framebuffer<MP_FaceDetector>(self_in, framebuffer_obj);

    auto &detect_results = self->model->run(self->img);
    if (detect_results.size() == 0) {
        return mp_const_none;
    }

    mp_obj_t list = mp_obj_new_list(0, NULL);
    for (const auto &res : detect_results) {
        mp_obj_t dict = mp_obj_new_dict(3);
        mp_obj_dict_store(dict, mp_obj_new_str_from_cstr("score"), mp_obj_new_float(res.score));
        mp_obj_dict_store(dict, mp_obj_new_str_from_cstr("box"), make_box_tuple(res.box));
        mp_obj_dict_store(dict, mp_obj_new_str_from_cstr("features"),
                          self->return_features ? make_keypoints_or_none(res.keypoint) : mp_const_none);
        mp_obj_list_append(list, dict);
    }
    return list;
}
static MP_DEFINE_CONST_FUN_OBJ_2_CXX(face_detector_detect_obj, face_detector_detect);

static const mp_rom_map_elem_t face_detector_locals_dict_table[] = {
    { MP_ROM_QSTR(MP_QSTR_run), MP_ROM_PTR(&face_detector_detect_obj) },
    { MP_ROM_QSTR(MP_QSTR___del__), MP_ROM_PTR(&face_detector_del_obj) },
};
static MP_DEFINE_CONST_DICT(face_detector_locals_dict, face_detector_locals_dict_table);

static void print(const mp_print_t *print, mp_obj_t self_in, mp_print_kind_t kind) {
    mp_printf(print, "Face detector object");
}

} // namespace mp_esp_dl::FaceDetector

MP_DEFINE_CONST_OBJ_TYPE(
    mp_face_detector_type,
    MP_QSTR_FaceDetector,
    MP_TYPE_FLAG_NONE,
    make_new, (const void *)mp_esp_dl::FaceDetector::face_detector_make_new,
    print, (const void *)mp_esp_dl::FaceDetector::print,
    attr, (const void *)mp_esp_dl::FaceDetector::face_detector_attr,
    locals_dict, &mp_esp_dl::FaceDetector::face_detector_locals_dict
);

#endif // MP_DL_FACE_DETECTOR_ENABLED
