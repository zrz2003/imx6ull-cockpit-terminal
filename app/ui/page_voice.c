/* Xiaozhi voice assistant page. */
#include <stdio.h>
#include <string.h>

#include "lvgl.h"
#include "image_conf.h"
#include "font_conf.h"
#include "page_conf.h"
#include "xz_voice.h"

#define COLOR_IDLE      0x2B2B2B
#define COLOR_ACTIVATING 0x1F94D2
#define COLOR_LISTENING 0x27AE60
#define COLOR_THINKING  0xE67E22
#define COLOR_SPEAKING  0x8E44AD
#define COLOR_ERROR     0xC0392B

#define REPLY_BUF_SIZE  320

static lv_style_t page_style;
static lv_obj_t *orb;
static lv_obj_t *orb_icon;
static lv_obj_t *status_label;
static lv_obj_t *user_label;
static lv_obj_t *reply_label;
static lv_obj_t *btn_label;
static lv_obj_t *btn;
static lv_timer_t *poll_timer;

static int voice_state = XZ_EV_NONE;
static int want_running = 0;
static char user_text[512];
static char reply_buf[REPLY_BUF_SIZE];
static char error_text[160];

static void page_style_init(void)
{
    lv_style_init(&page_style);
    if (lv_style_is_empty(&page_style) == false)
        lv_style_reset(&page_style);

    lv_style_set_bg_color(&page_style, lv_color_hex(0x000000));
    lv_style_set_radius(&page_style, 0);
    lv_style_set_border_width(&page_style, 0);
    lv_style_set_pad_all(&page_style, 0);
    lv_style_set_outline_width(&page_style, 0);
}

static void obj_font_set(lv_obj_t *obj, uint16_t size)
{
    lv_font_t *font = get_font(FONT_TYPE_CN, size);

    if (font != NULL)
        lv_obj_set_style_text_font(obj, font, LV_PART_MAIN);
}

static const char *state_text(int ev)
{
    switch (ev) {
    case XZ_EV_ACTIVATING: return "正在激活设备…";
    case XZ_EV_CONNECTING: return "正在连接小智…";
    case XZ_EV_READY:      return "我在听，请说话";
    case XZ_EV_LISTENING:  return "听到你说话了…";
    case XZ_EV_THINKING:   return "让我想想…";
    case XZ_EV_SPEAKING:   return "小智正在回答";
    case XZ_EV_STOPPED:    return "已结束，点按钮重新开始";
    case XZ_EV_ERROR:      return error_text[0] ? error_text : "出错了，正在重试";
    default:               return "点“开始对话”唤醒小智";
    }
}

static lv_color_t state_color(int ev)
{
    switch (ev) {
    case XZ_EV_ACTIVATING:
    case XZ_EV_CONNECTING: return lv_color_hex(COLOR_ACTIVATING);
    case XZ_EV_READY:      return lv_color_hex(0x34495E);
    case XZ_EV_LISTENING:  return lv_color_hex(COLOR_LISTENING);
    case XZ_EV_THINKING:   return lv_color_hex(COLOR_THINKING);
    case XZ_EV_SPEAKING:   return lv_color_hex(COLOR_SPEAKING);
    case XZ_EV_ERROR:      return lv_color_hex(COLOR_ERROR);
    default:               return lv_color_hex(COLOR_IDLE);
    }
}

static int state_is_live(int ev)
{
    return ev == XZ_EV_ACTIVATING || ev == XZ_EV_CONNECTING ||
           ev == XZ_EV_READY || ev == XZ_EV_LISTENING ||
           ev == XZ_EV_THINKING || ev == XZ_EV_SPEAKING;
}

static void refresh_state(void)
{
    lv_obj_set_style_bg_color(orb, state_color(voice_state), LV_PART_MAIN);
    lv_label_set_text(status_label, state_text(voice_state));

    if (state_is_live(voice_state) || xz_voice_is_running()) {
        lv_label_set_text(btn_label, "结束对话");
    } else {
        lv_label_set_text(btn_label, "开始对话");
    }
}

static void set_user_text(const char *text)
{
    snprintf(user_text, sizeof(user_text), "%s", text);
    lv_label_set_text(user_label, user_text);
}

static void append_reply_text(const char *text)
{
    size_t used = strlen(reply_buf);

    if (used + strlen(text) + 1 >= sizeof(reply_buf)) {

        reply_buf[0] = '\0';
        used = 0;
    }

    snprintf(reply_buf + used, sizeof(reply_buf) - used, "%s", text);
    lv_label_set_text(reply_label, reply_buf);
}

static void poll_voice_events(void)
{
    xz_event_t ev;
    char text[256];
    int changed = 0;

    while (xz_voice_poll(&ev, text, sizeof(text)) == 0) {
        changed = 1;

        switch (ev) {
        case XZ_EV_USER_TEXT:
            set_user_text(text);
            reply_buf[0] = '\0';
            lv_label_set_text(reply_label, "");
            break;

        case XZ_EV_REPLY_TEXT:
            append_reply_text(text);
            break;

        case XZ_EV_ERROR:
            snprintf(error_text, sizeof(error_text), "%s", text);
            voice_state = XZ_EV_ERROR;
            break;

        case XZ_EV_STOPPED:
            voice_state = XZ_EV_STOPPED;
            error_text[0] = '\0';
            reply_buf[0] = '\0';
            lv_label_set_text(reply_label, "");
            break;

        default:

            voice_state = ev;
            if (ev != XZ_EV_ACTIVATING && ev != XZ_EV_CONNECTING)
                error_text[0] = '\0';
            break;
        }
    }

    if (changed)
        refresh_state();
}

static void poll_timer_cb(lv_timer_t *t)
{
    (void)t;

    poll_voice_events();

    if (want_running && !xz_voice_is_running() && !state_is_live(voice_state)) {
        if (xz_voice_start() == 0) {
            voice_state = XZ_EV_ACTIVATING;
            error_text[0] = '\0';
            refresh_state();
        }
    }
}

static void btn_click_cb(lv_event_t *e)
{
    (void)e;

    if (state_is_live(voice_state) || xz_voice_is_running()) {
        want_running = 0;
        xz_voice_stop();
        lv_label_set_text(btn_label, "正在结束…");
        lv_label_set_text(status_label, "正在断开…");
        return;
    }

    want_running = 1;
    if (xz_voice_start() == 0) {
        voice_state = XZ_EV_ACTIVATING;
        error_text[0] = '\0';
        reply_buf[0] = '\0';
        set_user_text("");
        lv_label_set_text(reply_label, "");
        refresh_state();
    } else {
        lv_label_set_text(status_label, "上一轮还在退出，稍等一下");
    }
}

static void delete_current_page(lv_style_t *style)
{
    lv_obj_t *act_scr = lv_scr_act();
    lv_disp_t *d = lv_obj_get_disp(act_scr);

    if (d->prev_scr == NULL && (d->scr_to_load == NULL || d->scr_to_load == act_scr)) {
        lv_obj_clean(act_scr);
        lv_style_reset(style);
    }
}

static void back_click_cb(lv_event_t *e)
{
    (void)e;

    if (poll_timer != NULL) {
        lv_timer_del(poll_timer);
        poll_timer = NULL;
    }

    want_running = 0;
    xz_voice_stop();

    delete_current_page(&page_style);
    init_page_main();
}

static void init_back_view(lv_obj_t *parent)
{
    lv_obj_t *cont = lv_obj_create(parent);
    lv_obj_set_size(cont, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_add_style(cont, &page_style, LV_PART_MAIN);
    lv_obj_align(cont, LV_ALIGN_TOP_LEFT, 20, 14);

    lv_obj_t *img_back = lv_img_create(cont);
    lv_img_set_src(img_back, GET_IMAGE_PATH("icon_back.png"));
    lv_obj_align(img_back, LV_ALIGN_LEFT_MID, 10, 0);

    lv_obj_t *label = lv_label_create(cont);
    obj_font_set(label, 24);
    lv_label_set_text(label, "小智对话");
    lv_obj_align_to(label, img_back, LV_ALIGN_OUT_RIGHT_MID, 15, -4);
    lv_obj_set_style_text_color(label, lv_color_hex(0xffffff), LV_PART_MAIN);

    lv_obj_add_flag(cont, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(cont, back_click_cb, LV_EVENT_CLICKED, NULL);
}

static void init_orb_view(lv_obj_t *parent)
{
    orb = lv_obj_create(parent);
    lv_obj_set_size(orb, 260, 260);
    lv_obj_align(orb, LV_ALIGN_LEFT_MID, 90, 20);
    lv_obj_set_style_radius(orb, 130, LV_PART_MAIN);
    lv_obj_set_style_border_width(orb, 4, LV_PART_MAIN);
    lv_obj_set_style_border_color(orb, lv_color_hex(0x4A4A4A), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(orb, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(orb, lv_color_hex(COLOR_IDLE), LV_PART_MAIN);
    lv_obj_clear_flag(orb, LV_OBJ_FLAG_SCROLLABLE);

    orb_icon = lv_img_create(orb);
    lv_img_set_src(orb_icon, GET_IMAGE_PATH("img_ai.png"));
    lv_img_set_zoom(orb_icon, 358);
    lv_obj_align(orb_icon, LV_ALIGN_TOP_MID, 0, 30);
    lv_obj_set_style_img_opa(orb_icon, LV_OPA_90, LV_PART_MAIN);

    status_label = lv_label_create(orb);
    obj_font_set(status_label, 22);
    lv_label_set_text(status_label, state_text(XZ_EV_NONE));
    lv_obj_set_style_text_color(status_label, lv_color_hex(0xffffff), LV_PART_MAIN);
    lv_obj_set_style_text_align(status_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_long_mode(status_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(status_label, 210);
    lv_obj_align(status_label, LV_ALIGN_BOTTOM_MID, 0, -28);
}

static void init_subtitle_view(lv_obj_t *parent)
{
    lv_obj_t *panel = lv_obj_create(parent);
    lv_obj_set_size(panel, 560, 330);
    lv_obj_align(panel, LV_ALIGN_TOP_RIGHT, -40, 90);
    lv_obj_add_style(panel, &page_style, LV_PART_MAIN);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0x101010), LV_PART_MAIN);
    lv_obj_set_style_radius(panel, 18, LV_PART_MAIN);
    lv_obj_set_style_pad_all(panel, 24, LV_PART_MAIN);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *you = lv_label_create(panel);
    obj_font_set(you, 20);
    lv_label_set_text(you, "你说");
    lv_obj_set_style_text_color(you, lv_color_hex(0x7F8C8D), LV_PART_MAIN);
    lv_obj_align(you, LV_ALIGN_TOP_LEFT, 0, 0);

    user_label = lv_label_create(panel);
    obj_font_set(user_label, 24);
    lv_label_set_text(user_label, "—");
    lv_obj_set_style_text_color(user_label, lv_color_hex(0xECF0F1), LV_PART_MAIN);
    lv_label_set_long_mode(user_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(user_label, 500);
    lv_obj_align(user_label, LV_ALIGN_TOP_LEFT, 0, 34);

    lv_obj_t *xz = lv_label_create(panel);
    obj_font_set(xz, 20);
    lv_label_set_text(xz, "小智");
    lv_obj_set_style_text_color(xz, lv_color_hex(0x7F8C8D), LV_PART_MAIN);
    lv_obj_align(xz, LV_ALIGN_TOP_LEFT, 0, 130);

    reply_label = lv_label_create(panel);
    obj_font_set(reply_label, 24);
    lv_label_set_text(reply_label, "—");
    lv_obj_set_style_text_color(reply_label, lv_color_hex(0x2ECC71), LV_PART_MAIN);
    lv_label_set_long_mode(reply_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(reply_label, 500);
    lv_obj_align(reply_label, LV_ALIGN_TOP_LEFT, 0, 164);
}

static void init_bottom_view(lv_obj_t *parent)
{
    lv_obj_t *mac_label = lv_label_create(parent);
    obj_font_set(mac_label, 16);
    lv_label_set_text_fmt(mac_label, "设备 %s", xz_voice_device_mac());
    lv_obj_set_style_text_color(mac_label, lv_color_hex(0x5D6D7E), LV_PART_MAIN);
    lv_obj_align(mac_label, LV_ALIGN_BOTTOM_LEFT, 30, -18);

    lv_obj_t *tip = lv_label_create(parent);
    obj_font_set(tip, 16);
    lv_label_set_text(tip, "说话不用按按钮，直接说“开灯 / 关灯”试试");
    lv_obj_set_style_text_color(tip, lv_color_hex(0x5D6D7E), LV_PART_MAIN);
    lv_obj_align(tip, LV_ALIGN_BOTTOM_LEFT, 30, -44);

    btn = lv_btn_create(parent);
    lv_obj_set_size(btn, 220, 66);
    lv_obj_align(btn, LV_ALIGN_BOTTOM_RIGHT, -40, -26);
    lv_obj_set_style_radius(btn, 33, LV_PART_MAIN);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x1F94D2), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(btn, 0, LV_PART_MAIN);
    lv_obj_clear_state(btn, LV_STATE_FOCUS_KEY);
    lv_obj_add_event_cb(btn, btn_click_cb, LV_EVENT_CLICKED, NULL);

    btn_label = lv_label_create(btn);
    obj_font_set(btn_label, 24);
    lv_label_set_text(btn_label, "开始对话");
    lv_obj_align(btn_label, LV_ALIGN_CENTER, 0, -2);
    lv_obj_set_style_text_color(btn_label, lv_color_hex(0xffffff), LV_PART_MAIN);
}

void init_page_voice(void)
{
    lv_obj_t *cont;

    page_style_init();
    voice_state = XZ_EV_NONE;
    user_text[0] = '\0';
    reply_buf[0] = '\0';
    error_text[0] = '\0';

    cont = lv_obj_create(lv_scr_act());
    lv_obj_set_size(cont, LV_PCT(100), LV_PCT(100));
    lv_obj_add_style(cont, &page_style, LV_PART_MAIN);

    init_back_view(cont);
    init_orb_view(cont);
    init_subtitle_view(cont);
    init_bottom_view(cont);

    refresh_state();

    poll_timer = lv_timer_create(poll_timer_cb, 100, NULL);

    want_running = 1;
    if (xz_voice_is_running()) {
        voice_state = XZ_EV_CONNECTING;
    } else if (xz_voice_start() == 0) {
        voice_state = XZ_EV_ACTIVATING;
    }
    refresh_state();

    printf("[page] 小智对话页面已打开\n");
}
