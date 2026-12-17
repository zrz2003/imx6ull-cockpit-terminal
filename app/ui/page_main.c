/* Main page: clock, weather and menu entries. */
#include <stdio.h>
#include "lvgl.h"
#include "image_conf.h"
#include "font_conf.h"
#include <stdlib.h>
#include <time.h>
#include "http_manager.h"
#include "page_conf.h"

#ifndef PAGE_MAIN_DEBUG
#define PAGE_MAIN_DEBUG 0
#endif

static lv_obj_t *weather_label;
static char weather_info[50];
static lv_timer_t * timer;

static void weather_callback_func(char *data){
    printf("---->%s\n",data);
    strcpy(weather_info,data);
}

static lv_obj_t *time_label;

static lv_style_t com_style;

static void com_style_init(void)
{

    lv_style_init(&com_style);

    if (lv_style_is_empty(&com_style) == false)
        lv_style_reset(&com_style);

    lv_style_set_bg_color(&com_style, lv_color_hex(0x000000));
    lv_style_set_radius(&com_style, 0);
    lv_style_set_border_width(&com_style, 0);
    lv_style_set_pad_all(&com_style, 0);
    lv_style_set_outline_width(&com_style, 0);
}

static void obj_font_set(lv_obj_t *obj, int type, uint16_t weight){
    lv_font_t *font = get_font(type, weight);
    if (font != NULL)
        lv_obj_set_style_text_font(obj, font, LV_PART_MAIN);
}

static lv_obj_t *init_info_view(lv_obj_t *parent){
    lv_obj_t *cont = lv_obj_create(parent);
    lv_obj_set_size(cont, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_add_style(cont, &com_style, LV_PART_MAIN);

    time_label = lv_label_create(cont);
    obj_font_set(time_label, FONT_TYPE_CN, 60);
    lv_label_set_text(time_label, "13:14");
    lv_obj_set_style_text_color(time_label, lv_color_hex(0xffffff), LV_PART_MAIN);
    lv_obj_align(time_label, LV_ALIGN_TOP_MID, 0, 0);

    weather_label = lv_label_create(cont);
    obj_font_set(weather_label, FONT_TYPE_CN, 24);
    lv_label_set_text(weather_label, "成都 多云 25℃");
    lv_obj_set_style_text_color(weather_label, lv_color_hex(0xffffff), LV_PART_MAIN);
    lv_obj_align(weather_label, LV_ALIGN_TOP_MID, 0, -10);

    return cont;
}

void timer_cb_func(lv_timer_t * timer)
{
    setenv("TZ", "CST-8", 1);
    tzset();
    time_t seconds;
    time(&seconds);
    struct tm *timeinfo;
    timeinfo = localtime(&seconds);
#if PAGE_MAIN_DEBUG
    printf("Seconds since Epoch: %ld\n", seconds);
    printf("%d-%02d-%02d %02d:%02d:%02d\n",
           timeinfo->tm_year + 1900,
           timeinfo->tm_mon + 1,
           timeinfo->tm_mday,
           timeinfo->tm_hour,
           timeinfo->tm_min,
           timeinfo->tm_sec);
#endif
    lv_label_set_text_fmt(time_label,"%02d:%02d",timeinfo->tm_hour,timeinfo->tm_min);
    lv_label_set_text(weather_label,weather_info);
}

static void init_timer(void) {
    timer = lv_timer_create(timer_cb_func, 1000,  NULL);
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
    if(timer != NULL)
        lv_timer_del(timer);
    timer = NULL;
}

static void lv_event_cb_func(lv_event_t *e){
    char *str = (char *)lv_event_get_user_data(e);
    printf("%s click\n", str);
    deinit_timer();
    if(strcmp(str,"小智对话\0") == 0){
        delete_current_page(&com_style);
        init_page_voice();
    }else if(strcmp(str,"闹钟设置\0") == 0){
        delete_current_page(&com_style);
        init_page_alarm();
    }else if(strcmp(str,"系统设置\0") == 0){
        delete_current_page(&com_style);
        init_page_setting();
    }
}

static void init_item(lv_obj_t *parent, const char *img_url, const char *str){
    lv_obj_t *cont = lv_obj_create(parent);
    lv_obj_set_size(cont, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_add_style(cont, &com_style, LV_PART_MAIN);

    lv_obj_t * img = lv_img_create(cont);
    lv_img_set_src(img, img_url);
    lv_obj_align(img,LV_ALIGN_TOP_MID,0,0);

    lv_obj_t * label = lv_label_create(cont);
    obj_font_set(label, FONT_TYPE_CN, 20);
    lv_label_set_text(label, str);
    lv_obj_align_to(label, img, LV_ALIGN_OUT_BOTTOM_MID, 0, 7);
    lv_obj_set_style_text_color(label, lv_color_hex(0xffffff), LV_PART_MAIN);

    lv_obj_add_flag(cont, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(cont, lv_event_cb_func, LV_EVENT_CLICKED, lv_label_get_text(label));
}

static lv_obj_t *init_item_view(lv_obj_t *parent){
    lv_obj_t *cont = lv_obj_create(parent);
    lv_obj_set_size(cont, 460, LV_SIZE_CONTENT);
    lv_obj_add_style(cont, &com_style, LV_PART_MAIN);
    lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_ROW);
    lv_obj_set_scrollbar_mode(cont, LV_SCROLLBAR_MODE_OFF);

    init_item(cont,GET_IMAGE_PATH("img_ai.png"),"小智对话");
    init_item(cont,GET_IMAGE_PATH("icon_menu_tomato_time.png"),"番茄时钟");
    init_item(cont,GET_IMAGE_PATH("icon_menu_time.png"),"闹钟设置");
    init_item(cont,GET_IMAGE_PATH("icon_menu_dial.png"),"表盘设置");
    init_item(cont,GET_IMAGE_PATH("icon_stm32cubemx.png"),"快捷键");
    init_item(cont,GET_IMAGE_PATH("icon_menu_city.png"),"系统设置");
    init_item(cont,GET_IMAGE_PATH("icon_language.png"),"小游戏");
    init_item(cont,GET_IMAGE_PATH("icon_menu_tomato_time.png"),"番茄时钟");

    return cont;
}

void init_page_main(void)
{
    com_style_init();
    lv_obj_t *cont = lv_obj_create(lv_scr_act());
    lv_obj_set_size(cont, LV_PCT(100), LV_PCT(100));
    lv_obj_add_style(cont, &com_style, LV_PART_MAIN);

    lv_obj_t *img = lv_img_create(cont);
    lv_img_set_src(img, GET_IMAGE_PATH("icon_watch.png"));
    lv_obj_align(img, LV_ALIGN_LEFT_MID, 30, 0);

    lv_obj_t *info_view = init_info_view(cont);
    lv_obj_align_to(info_view, img, LV_ALIGN_OUT_RIGHT_MID, 60, 10);

    lv_obj_t *item_view = init_item_view(cont);
    lv_obj_align_to(item_view, info_view, LV_ALIGN_OUT_RIGHT_MID, 80, 0);

    init_timer();

    http_set_weather_callback(weather_callback_func);
    http_get_weather_async("SlHK4SbqIXikzarBO","chengdu");
}
