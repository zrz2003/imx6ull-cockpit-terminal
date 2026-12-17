/* Alarm page: minute roller and set/cancel button. */
#include <stdio.h>
#include "lvgl.h"
#include "image_conf.h"
#include "font_conf.h"
#include "page_conf.h"

static int set_time = 0;
static lv_obj_t *set_label = NULL;
static lv_obj_t *set_btn = NULL;
static lv_obj_t *time_label;
static lv_timer_t * refresh_timer;

static lv_style_t com_style;

static void com_style_init(){

    lv_style_init(&com_style);

    if(lv_style_is_empty(&com_style) == false)
        lv_style_reset(&com_style);

    lv_style_set_bg_color(&com_style,lv_color_hex(0x000000));
    lv_style_set_radius(&com_style,0);
    lv_style_set_border_width(&com_style,0);
    lv_style_set_pad_all(&com_style,0);
    lv_style_set_outline_width(&com_style,0);
}

static void obj_font_set(lv_obj_t *obj,int type, uint16_t weight){
    lv_font_t* font = get_font(type, weight);
    if(font != NULL)
        lv_obj_set_style_text_font(obj, font, LV_PART_MAIN);
}

static void delete_current_page(lv_style_t *style){
    lv_obj_t * act_scr = lv_scr_act();
    lv_disp_t * d = lv_obj_get_disp(act_scr);
    if (d->prev_scr == NULL && (d->scr_to_load == NULL || d->scr_to_load == act_scr))
    {
        lv_obj_clean(act_scr);
        lv_style_reset(style);
    }
}

static void deinit_timer(){
    if(refresh_timer != NULL)
        lv_timer_del(refresh_timer);
    refresh_timer = NULL;
}

static void back_click_event_cb_func(lv_event_t * e){
    printf("obj click\n");
    deinit_timer();
    delete_current_page(&com_style);
    init_page_main();
}

static void btn_click_event_cb_func(lv_event_t * e){
    printf("btn click\n");
    lv_label_set_text_fmt(set_label, "设置成功，%d分钟提醒",set_time);
    lv_obj_t * label = lv_obj_get_child(set_btn,0);
    char *text = lv_label_get_text(label);
    if(strcmp(text,"设置") == 0){
        lv_label_set_text(label,"取消");
        lv_obj_clear_flag(set_label,LV_OBJ_FLAG_HIDDEN);
    }else{
        lv_label_set_text(label,"设置");
        lv_obj_add_flag(set_label,LV_OBJ_FLAG_HIDDEN);
    }
}

static void event_handler(lv_event_t * e)
{
    lv_obj_t * roller = lv_event_get_target(e);
    int id = lv_roller_get_selected(roller);
    printf("roller id = %d\n",id);
    set_time = id;
}

static void init_back_view(lv_obj_t *parent){
    lv_obj_t * cont = lv_obj_create(parent);
    lv_obj_set_size(cont,LV_SIZE_CONTENT,LV_SIZE_CONTENT);
    lv_obj_add_style(cont,&com_style,LV_PART_MAIN);
    lv_obj_align(cont,LV_ALIGN_TOP_LEFT,0,10);

    lv_obj_t * img_back = lv_img_create(cont);
    lv_img_set_src(img_back, GET_IMAGE_PATH("icon_back.png"));
    lv_obj_align(img_back,LV_ALIGN_LEFT_MID,20,0);

    lv_obj_t * img_set = lv_img_create(cont);
    lv_img_set_src(img_set, GET_IMAGE_PATH("icon_alarm.png"));
    lv_obj_align_to(img_set,img_back,LV_ALIGN_OUT_RIGHT_MID,15,0);

    lv_obj_t *label = lv_label_create(cont);
    obj_font_set(label,FONT_TYPE_CN,24);
    lv_label_set_text(label, "闹钟设置");
    lv_obj_align_to(label,img_set,LV_ALIGN_OUT_RIGHT_MID,5,-5);
    lv_obj_set_style_text_color(label,lv_color_hex(0xffffff),LV_PART_MAIN);

    lv_obj_add_event_cb(cont,back_click_event_cb_func,LV_EVENT_CLICKED,NULL);
}

static lv_obj_t *  init_alarm_setting_view(){
    lv_obj_t * cont = lv_obj_create(lv_scr_act());
    lv_obj_set_size(cont,LV_SIZE_CONTENT,LV_SIZE_CONTENT);
    lv_obj_add_style(cont,&com_style,LV_PART_MAIN);
    lv_obj_center(cont);

    lv_obj_t * icon = lv_img_create(cont);
    lv_img_set_src(icon, GET_IMAGE_PATH("icon_alarm.png"));
    lv_obj_align(icon,LV_ALIGN_LEFT_MID,0,0);

    lv_obj_t *roller = lv_roller_create(cont);
    lv_roller_set_options(roller,
                        "0\n"
                        "1\n"
                        "2\n"
                        "3\n"
                        "4\n"
                        "5\n"
                        "6",
                        LV_ROLLER_MODE_INFINITE);

    lv_obj_set_style_bg_color(roller,lv_color_hex(0x000000),LV_PART_MAIN);

    lv_obj_set_style_text_color(roller,lv_color_hex(0xffffff),LV_PART_MAIN);

    lv_obj_set_style_border_width(roller,0,LV_PART_MAIN);

    lv_obj_set_style_bg_color(roller,lv_color_hex(0x000000),LV_PART_SELECTED);

    lv_obj_set_style_text_color(roller,lv_color_hex(0xffffff),LV_PART_SELECTED);

    lv_obj_clear_state(roller,LV_STATE_FOCUS_KEY);
    lv_obj_align_to(roller,icon,LV_ALIGN_OUT_RIGHT_MID,0,0);
    lv_font_t * select_font = get_font(FONT_TYPE_CN,30);
    lv_font_t * unselect_font = get_font(FONT_TYPE_CN,20);
    lv_obj_set_style_text_font(roller,select_font,LV_PART_SELECTED);
    lv_obj_set_style_text_font(roller,unselect_font,LV_PART_MAIN);
    lv_obj_add_event_cb(roller, event_handler, LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_t *label = lv_label_create(cont);
    obj_font_set(label,FONT_TYPE_CN,24);
    lv_label_set_text(label, "分钟后提醒我");
    lv_obj_align_to(label,roller,LV_ALIGN_OUT_RIGHT_MID,0,-5);
    lv_obj_set_style_text_color(label,lv_color_hex(0xffffff),LV_PART_MAIN);

    return cont;
}

static lv_obj_t * init_btn(lv_obj_t * parent,const char * str){
    lv_obj_t * btn = lv_btn_create(parent);

    lv_obj_add_style(btn,&com_style,LV_PART_MAIN);

    lv_obj_set_size(btn,171,66);

    lv_obj_clear_state(btn,LV_STATE_FOCUS_KEY);

    lv_obj_set_style_border_width(btn, 0,LV_PART_MAIN);
    lv_obj_set_style_shadow_width(btn, 0,LV_PART_MAIN);

    lv_obj_set_style_radius(btn,35,LV_PART_MAIN);

    lv_obj_set_style_bg_color(btn,lv_color_hex(0x1F94D2),0);
    lv_obj_add_event_cb(btn,btn_click_event_cb_func,LV_EVENT_CLICKED,NULL);

    lv_obj_t * label = lv_label_create(btn);
    obj_font_set(label,FONT_TYPE_CN,25);
    lv_label_set_text(label, str);

    lv_obj_align(label,LV_ALIGN_CENTER,0,-5);
    return btn;
}

void init_page_alarm(){
    com_style_init();
    lv_obj_t * cont = lv_obj_create(lv_scr_act());
    lv_obj_set_size(cont,LV_PCT(100),LV_PCT(100));
    lv_obj_add_style(cont,&com_style,LV_PART_MAIN);

    lv_obj_t * img_bg = lv_img_create(cont);
    lv_img_set_src(img_bg, GET_IMAGE_PATH("bg_tomato_time.png"));
    lv_obj_align(img_bg,LV_ALIGN_RIGHT_MID,0,0);

    init_back_view(cont);

    lv_obj_t *setting_view = init_alarm_setting_view(cont);

    set_btn = init_btn(cont,"设置");
    lv_obj_align_to(set_btn,setting_view,LV_ALIGN_OUT_RIGHT_MID,40,0);

    set_label = lv_label_create(cont);
    obj_font_set(set_label,FONT_TYPE_CN,24);
    lv_label_set_text(set_label, "");
    lv_obj_align_to(set_label,set_btn,LV_ALIGN_OUT_RIGHT_MID,10,-5);
    lv_obj_set_style_text_color(set_label,lv_color_hex(0xffffff),LV_PART_MAIN);
}
