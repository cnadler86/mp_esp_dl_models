#pragma once

#define MP_ESPDL_PIX_RGB888   (0)
#define MP_ESPDL_PIX_GRAY     (6)
#define MP_ESPDL_PIX_RGB565LE (9)
#define MP_ESPDL_PIX_RGB565BE (10)

#ifdef __cplusplus
#include "dl_image_define.hpp"
#include <memory>
#include <vector>

static_assert(MP_ESPDL_PIX_RGB888 == dl::image::DL_IMAGE_PIX_TYPE_RGB888, "RGB888 enum mismatch");
static_assert(MP_ESPDL_PIX_GRAY == dl::image::DL_IMAGE_PIX_TYPE_GRAY, "GRAY enum mismatch");
static_assert(MP_ESPDL_PIX_RGB565LE == dl::image::DL_IMAGE_PIX_TYPE_RGB565LE, "RGB565LE enum mismatch");
static_assert(MP_ESPDL_PIX_RGB565BE == dl::image::DL_IMAGE_PIX_TYPE_RGB565BE, "RGB565BE enum mismatch");

extern "C" {
#endif

#include "py/obj.h"
#include "py/runtime.h"
#include "py/mperrno.h"
#include "lib/mpfile.h"

extern const mp_obj_type_t mp_face_detector_type;
extern const mp_obj_type_t mp_image_net_type;
extern const mp_obj_type_t mp_human_detector_type;
extern const mp_obj_type_t mp_face_recognizer_type;
extern const mp_obj_type_t mp_coco_detector_type;
extern const mp_obj_type_t mp_cat_detector_type;
extern const mp_obj_type_t mp_dog_detector_type;
extern const mp_obj_type_t mp_hand_detector_type;
extern const mp_obj_type_t mp_hand_gesture_type;
extern const mp_obj_type_t mp_pose_detector_type;
extern const mp_obj_type_t mp_motion_detector_type;
extern const mp_obj_type_t mp_color_detector_type;
extern const mp_obj_type_t mp_qr_reader_type;

#define MP_DEFINE_CONST_FUN_OBJ_0_CXX(obj_name, fun_name) \
    const mp_obj_fun_builtin_fixed_t obj_name = {.base = &mp_type_fun_builtin_0, .fun = {._0 = fun_name }}

#define MP_DEFINE_CONST_FUN_OBJ_1_CXX(obj_name, fun_name) \
    const mp_obj_fun_builtin_fixed_t obj_name = { .base = &mp_type_fun_builtin_1, .fun = {._1 = fun_name }}

#define MP_DEFINE_CONST_FUN_OBJ_2_CXX(obj_name, fun_name) \
    const mp_obj_fun_builtin_fixed_t obj_name = { .base = &mp_type_fun_builtin_2, .fun = {._2 = fun_name }}

#define MP_DEFINE_CONST_FUN_OBJ_3_CXX(obj_name, fun_name) \
    const mp_obj_fun_builtin_fixed_t obj_name = { .base = &mp_type_fun_builtin_3, .fun = {._3 = fun_name }}

#define MP_DEFINE_CONST_FUN_OBJ_VAR_CXX(obj_name, n_args_min, fun_name) \
    const mp_obj_fun_builtin_var_t obj_name = \
    {.base = {.type = &mp_type_fun_builtin_var}, .sig = MP_OBJ_FUN_MAKE_SIG(n_args_min, MP_OBJ_FUN_ARGS_MAX, false), .fun = {.var = fun_name}}
#define MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN_CXX(obj_name, n_args_min, n_args_max, fun_name) \
    const mp_obj_fun_builtin_var_t obj_name = \
    {.base = {.type = &mp_type_fun_builtin_var}, .sig = MP_OBJ_FUN_MAKE_SIG(n_args_min, n_args_max, false), .fun = {.var = fun_name}}
#define MP_DEFINE_CONST_FUN_OBJ_KW_CXX(obj_name, n_args_min, fun_name) \
    const mp_obj_fun_builtin_var_t obj_name = \
    {.base = {.type = &mp_type_fun_builtin_var}, .sig = MP_OBJ_FUN_MAKE_SIG(n_args_min, MP_OBJ_FUN_ARGS_MAX, true), .fun = {.kw = fun_name}}

#ifdef __cplusplus
}
#endif

#ifdef __cplusplus

namespace mp_esp_dl {

    template <typename TModel>
    struct MP_DetectorBase {
        mp_obj_base_t base;
        dl::image::img_t img;
        std::shared_ptr<TModel> model;
    };

    inline void validate_vfs_model_path(const char *path) {
        if (!path || path[0] == '\0') {
            mp_raise_ValueError(MP_ERROR_TEXT("model path must not be empty"));
        }
        if (!mp_isfile(path)) {
            mp_raise_OSError(MP_ENOENT);
        }
    }

    template <typename TDetector, typename TModel, typename... TArgs>
    TDetector* make_new(const mp_obj_type_t* type, int width, int height,
                        dl::image::pix_type_t pix_type, TArgs&&... args) {
        if (width <= 0 || height <= 0) {
            mp_raise_ValueError(MP_ERROR_TEXT("width and height must be positive"));
        }
        TDetector* self = mp_obj_malloc_with_finaliser(TDetector, type);
        self->model = std::make_shared<TModel>(std::forward<TArgs>(args)...);
        if (!self->model) {
            mp_raise_msg(&mp_type_RuntimeError, MP_ERROR_TEXT("Failed to create model instance."));
        }
        self->img.width = width;
        self->img.height = height;
        self->img.pix_type = pix_type;
        self->img.data = nullptr;
        return self;
    }

    template <typename T>
    T *get_and_validate_framebuffer(mp_obj_t self_in, mp_obj_t framebuffer_obj) {
        T *self = static_cast<T *>(MP_OBJ_TO_PTR(self_in));

        mp_buffer_info_t bufinfo;
        mp_get_buffer_raise(framebuffer_obj, &bufinfo, MP_BUFFER_READ);

        size_t expected_size = self->img.bytes();
        if (bufinfo.len != expected_size) {
            mp_raise_ValueError(MP_ERROR_TEXT("Frame buffer size does not match the image size with the selected pixel format."));
        }

        self->img.data = bufinfo.buf;
        return self;
    }

    template <typename T>
    void espdl_obj_property(mp_obj_t self_in, qstr attr, mp_obj_t *dest) {
        T *self = static_cast<T *>(MP_OBJ_TO_PTR(self_in));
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
                default:
                    dest[1] = MP_OBJ_SENTINEL;
            }
        } else if (dest[1] != MP_OBJ_NULL) {
            switch (attr) {
                case MP_QSTR_width:
                    self->img.width = mp_obj_get_int(dest[1]);
                    break;
                case MP_QSTR_height:
                    self->img.height = mp_obj_get_int(dest[1]);
                    break;
                case MP_QSTR_pixel_format:
                    self->img.pix_type = static_cast<dl::image::pix_type_t>(mp_obj_get_int(dest[1]));
                    break;
                default:
                    return;
            }
            dest[0] = MP_OBJ_NULL;
        }
    }

    template <typename T>
    void espdl_detect_attr(mp_obj_t self_in, qstr attr, mp_obj_t *dest) {
        T *self = static_cast<T *>(MP_OBJ_TO_PTR(self_in));
        if (dest[0] == MP_OBJ_NULL) {
            switch (attr) {
                case MP_QSTR_score_thr:
                    dest[0] = mp_obj_new_float(self->model->get_score_thr());
                    return;
                case MP_QSTR_nms_thr:
                    dest[0] = mp_obj_new_float(self->model->get_nms_thr());
                    return;
                default:
                    break;
            }
        } else if (dest[1] != MP_OBJ_NULL) {
            switch (attr) {
                case MP_QSTR_score_thr:
                    self->model->set_score_thr(mp_obj_get_float(dest[1]));
                    dest[0] = MP_OBJ_NULL;
                    return;
                case MP_QSTR_nms_thr:
                    self->model->set_nms_thr(mp_obj_get_float(dest[1]));
                    dest[0] = MP_OBJ_NULL;
                    return;
                default:
                    break;
            }
        }
        espdl_obj_property<T>(self_in, attr, dest);
    }

    inline mp_obj_t make_box_tuple(const std::vector<int> &box) {
        mp_obj_t tuple[4];
        for (int i = 0; i < 4; ++i) {
            tuple[i] = mp_obj_new_int(i < (int)box.size() ? box[i] : 0);
        }
        return mp_obj_new_tuple(4, tuple);
    }

    inline mp_obj_t make_keypoints_or_none(const std::vector<int> &keypoint) {
        if (keypoint.size() < 10) {
            return mp_const_none;
        }
        mp_obj_t features[10];
        for (int i = 0; i < 10; ++i) {
            features[i] = mp_obj_new_int(keypoint[i]);
        }
        return mp_obj_new_tuple(10, features);
    }

} // namespace mp_esp_dl

#endif
