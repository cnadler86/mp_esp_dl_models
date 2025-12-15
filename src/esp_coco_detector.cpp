#include "mp_esp_dl.hpp"
#include "freertos/idf_additions.h"
#include "coco_detect.hpp"

#if MP_DL_COCO_DETECTOR_ENABLED

namespace mp_esp_dl::CocoDetector {

// Object
struct MP_CocoDetector : public MP_DetectorBase<COCODetect> {
};

// Constructor
static mp_obj_t coco_detector_make_new(const mp_obj_type_t *type, size_t n_args, size_t n_kw, const mp_obj_t *args) {
    enum { ARG_img_width, ARG_img_height, ARG_pixel_format, ARG_model, ARG_param_copy, ARG_lazy_load, ARG_score_thr, ARG_nms_thr };
    static const mp_arg_t allowed_args[] = {
        { MP_QSTR_width, MP_ARG_INT, {.u_int = 320} },
        { MP_QSTR_height, MP_ARG_INT, {.u_int = 240} },
        { MP_QSTR_pixel_format, MP_ARG_INT, {.u_int = dl::image::DL_IMAGE_PIX_TYPE_RGB888} },
#if CONFIG_COCO_DETECT_MODEL_IN_SDCARD
        { MP_QSTR_model, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_obj_new_str("models/coco_detect_yolo11n_320_s8_v3.espdl", 42)} },
#else
        { MP_QSTR_model, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = CONFIG_DEFAULT_COCO_DETECT_MODEL} },
#endif
        { MP_QSTR_param_copy, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_lazy_load, MP_ARG_KW_ONLY | MP_ARG_BOOL, {.u_bool = false} },
        { MP_QSTR_score_thr, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
        { MP_QSTR_nms_thr, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_obj = mp_const_none} },
    };

    mp_arg_val_t parsed_args[MP_ARRAY_SIZE(allowed_args)];
    mp_arg_parse_all_kw_array(n_args, n_kw, args, MP_ARRAY_SIZE(allowed_args), allowed_args, parsed_args);

    if (parsed_args[ARG_img_width].u_int <= 0 || parsed_args[ARG_img_height].u_int <= 0) {
        mp_raise_ValueError(MP_ERROR_TEXT("width and height must be positive"));
    }

#if CONFIG_COCO_DETECT_MODEL_IN_SDCARD
    // For SD card models, warn if param_copy is explicitly set since it has no effect
    if (parsed_args[ARG_param_copy].u_obj != mp_const_none) {
        mp_printf(&mp_plat_print, "Warning: param_copy parameter has no effect when model is loaded from SD card\n");
    }
    // For SD card models, warn if lazy_load is explicitly set since it has no effect
    if (!parsed_args[ARG_lazy_load].u_bool) {
        mp_printf(&mp_plat_print, "Warning: lazy_load parameter has no effect when model is loaded from SD card\n");
    }
    
    MP_CocoDetector *self = mp_esp_dl::make_new<MP_CocoDetector, COCODetect>(
        &mp_coco_detector_type, 
        parsed_args[ARG_img_width].u_int, 
        parsed_args[ARG_img_height].u_int,
        static_cast<dl::image::pix_type_t>(parsed_args[ARG_pixel_format].u_int),
        mp_obj_str_get_str(parsed_args[ARG_model].u_obj));
    
    // Set score_thr and nms_thr for SD card models
    if (parsed_args[ARG_score_thr].u_obj != mp_const_none) {
        self->model->set_score_thr(mp_obj_get_float(parsed_args[ARG_score_thr].u_obj));
    } else {
        self->model->set_score_thr(coco_detect::Yolo11n::default_score_thr);
    }
    
    if (parsed_args[ARG_nms_thr].u_obj != mp_const_none) {
        self->model->set_nms_thr(mp_obj_get_float(parsed_args[ARG_nms_thr].u_obj));
    } else {
        self->model->set_nms_thr(coco_detect::Yolo11n::default_nms_thr);
    }
#else
    // Handle param_copy logic - default to true, but allow auto-detection based on SPIRAM size
    bool param_copy = true;
    if (parsed_args[ARG_param_copy].u_obj != mp_const_none) {
        param_copy = mp_obj_is_true(parsed_args[ARG_param_copy].u_obj);
    } else {
        // Auto-detect based on SPIRAM size (original logic, but with 7MBs)
        if (heap_caps_get_total_size(MALLOC_CAP_SPIRAM) < 1024 * 1024 * 7) {
            param_copy = false;
        }
    }

    bool lazy_load = parsed_args[ARG_lazy_load].u_bool;

    MP_CocoDetector *self = mp_esp_dl::make_new<MP_CocoDetector, COCODetect>(
        &mp_coco_detector_type, 
        parsed_args[ARG_img_width].u_int, 
        parsed_args[ARG_img_height].u_int,
        static_cast<dl::image::pix_type_t>(parsed_args[ARG_pixel_format].u_int),
        static_cast<COCODetect::model_type_t>(parsed_args[ARG_model].u_int),
        param_copy,
        lazy_load);
    
    // Set score_thr and nms_thr using defaults from Yolo11n if not provided
    if (parsed_args[ARG_score_thr].u_obj != mp_const_none) {
        self->model->set_score_thr(mp_obj_get_float(parsed_args[ARG_score_thr].u_obj));
    } else {
        self->model->set_score_thr(coco_detect::Yolo11n::default_score_thr);
    }
    
    if (parsed_args[ARG_nms_thr].u_obj != mp_const_none) {
        self->model->set_nms_thr(mp_obj_get_float(parsed_args[ARG_nms_thr].u_obj));
    } else {
        self->model->set_nms_thr(coco_detect::Yolo11n::default_nms_thr);
    }
#endif
    return MP_OBJ_FROM_PTR(self);
}

// Destructor
static mp_obj_t coco_detector_del(mp_obj_t self_in) {
    MP_CocoDetector *self = static_cast<MP_CocoDetector *>(MP_OBJ_TO_PTR(self_in));
    self->model = nullptr;
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1_CXX(coco_detector_del_obj, coco_detector_del);

// Get and set methods
static void coco_detector_attr(mp_obj_t self_in, qstr attr, mp_obj_t *dest){
    MP_CocoDetector *self = static_cast<MP_CocoDetector *>(MP_OBJ_TO_PTR(self_in));
    
    if (dest[0] == MP_OBJ_NULL) {
        // Load (read attribute)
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
            case MP_QSTR_score_thr:
                dest[0] = mp_obj_new_float(self->model->get_score_thr());
                break;
            case MP_QSTR_nms_thr:
                dest[0] = mp_obj_new_float(self->model->get_nms_thr());
                break;
            default:
                dest[1] = MP_OBJ_SENTINEL;
        }
    } else if (dest[1] != MP_OBJ_NULL) {
        // Store (write attribute)
        switch (attr) {
            case MP_QSTR_width:
                self->img.width = mp_obj_get_int(dest[1]);
                dest[0] = MP_OBJ_NULL;
                break;
            case MP_QSTR_height:
                self->img.height = mp_obj_get_int(dest[1]);
                dest[0] = MP_OBJ_NULL;
                break;
            case MP_QSTR_pixel_format:
                self->img.pix_type = static_cast<dl::image::pix_type_t>(mp_obj_get_int(dest[1]));
                dest[0] = MP_OBJ_NULL;
                break;
            case MP_QSTR_score_thr:
                self->model->set_score_thr(mp_obj_get_float(dest[1]));
                dest[0] = MP_OBJ_NULL;
                break;
            case MP_QSTR_nms_thr:
                self->model->set_nms_thr(mp_obj_get_float(dest[1]));
                dest[0] = MP_OBJ_NULL;
                break;
            default:
                return;
        }
    }
}

// classify method
static mp_obj_t coco_detector_detect(mp_obj_t self_in, mp_obj_t framebuffer_obj) {
    MP_CocoDetector *self = mp_esp_dl::get_and_validate_framebuffer<MP_CocoDetector>(self_in, framebuffer_obj);

    auto &detect_results = self->model->run(self->img);

    if (detect_results.size() == 0) {
        return mp_const_none;
    }

    mp_obj_t list = mp_obj_new_list(0, NULL);
    for (const auto &res : detect_results) {
        mp_obj_t dict = mp_obj_new_dict(3);
        mp_obj_dict_store(dict, mp_obj_new_str_from_cstr("category"), mp_obj_new_int(res.category));
        mp_obj_dict_store(dict, mp_obj_new_str_from_cstr("score"), mp_obj_new_float(res.score));

        mp_obj_t tuple[4];
        for (int i = 0; i < 4; ++i) {
            tuple[i] = mp_obj_new_int(res.box[i]);
        }
        mp_obj_dict_store(dict, mp_obj_new_str_from_cstr("box"), mp_obj_new_tuple(4, tuple));
    
        mp_obj_list_append(list, dict);
    }
    return list;
}
static MP_DEFINE_CONST_FUN_OBJ_2_CXX(coco_detector_detect_obj, coco_detector_detect);

// Local dict
static const mp_rom_map_elem_t coco_detector_locals_dict_table[] = {
    { MP_ROM_QSTR(MP_QSTR_run), MP_ROM_PTR(&coco_detector_detect_obj) },
    { MP_ROM_QSTR(MP_QSTR___del__), MP_ROM_PTR(&coco_detector_del_obj) },
};
static MP_DEFINE_CONST_DICT(coco_detector_locals_dict, coco_detector_locals_dict_table);

// Print
static void print(const mp_print_t *print, mp_obj_t self_in, mp_print_kind_t kind) {
    mp_printf(print, "Coco detector object");
}

} //namespace

// Type
MP_DEFINE_CONST_OBJ_TYPE(
    mp_coco_detector_type,
    MP_QSTR_CocoDetector,
    MP_TYPE_FLAG_NONE,
    make_new, (const void *)mp_esp_dl::CocoDetector::coco_detector_make_new,
    print, (const void *)mp_esp_dl::CocoDetector::print,
    attr, (const void *)mp_esp_dl::CocoDetector::coco_detector_attr,
    locals_dict, &mp_esp_dl::CocoDetector::coco_detector_locals_dict
);

#endif // MP_DL_COCO_DETECTOR_ENABLED