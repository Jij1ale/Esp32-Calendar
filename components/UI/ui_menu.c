
#include "ui_menu.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#include <sys/time.h>
#include <time.h>
#include "app_security.h"
#include "app_weather.h"
#if 0 /* sealed: on-device voice assistant archived */
#include "app_voice.h"
#endif
#include "app_wifi.h"
#include "clock.h"
#include "dfplayer.h"
#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "fonts.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "ui_clock.h"
#include "ui_events.h"
#include "rtc_ds3231.h"
#define W 320
#define H 240
#define BG lv_color_hex(0x000000)
#define PANEL lv_color_hex(0x101010)
#define CENTER lv_color_hex(0x1C1C1C)
#define WHITE lv_color_hex(0xFFFFFF)
#define DIM lv_color_hex(0x7A7A7A)
#define ACCENT lv_color_hex(0xFFD447)
#define SWIPE_X 34
#define SWIPE_Y 42
#define WIFI_PAGE_SIZE 3
#define WIFI_SCAN_TASK_STACK 8192
#define WIFI_CONNECT_TASK_STACK 8192
#define WEATHER_FETCH_TASK_STACK 8192
typedef struct{lv_obj_t*root,*page_box[2],*summary_label,*city_label,*time_label,*day_btn[3],*lat_label,*lon_label,*status_label,*field_box[2];char lat[18],lon[18];uint8_t field,page,day;bool pressed;lv_point_t press,last;esp_err_t last_err;}weather_t;
typedef struct{lv_obj_t*root,*row[WIFI_PAGE_SIZE],*row_label[WIFI_PAGE_SIZE],*ssid_label,*status_label,*page_label,*password,*keyboard;lv_timer_t*status_timer;app_wifi_ap_record_t ap[APP_WIFI_SCAN_MAX_AP];uint16_t count;uint8_t page,key_mode;int8_t selected;bool scanning;esp_err_t last_err;char ssid[33],pass[65];}wifi_t;
static weather_t wt;static wifi_t wf;
static void settings_create(void);static void weather_create(void);static void wifi_settings_create(void);static void menu_create_async(void*ud);static void settings_create_async(void*ud){(void)ud;settings_create();}static void weather_create_async(void*ud){(void)ud;weather_create();}static void wifi_settings_create_async(void*ud){(void)ud;wifi_settings_create();}static void menu_create_async(void*ud){(void)ud;ui_menu_create();}
static lv_obj_t*obj(lv_obj_t*p,int32_t x,int32_t y,int32_t w,int32_t h){lv_obj_t*o=lv_obj_create(p);lv_obj_remove_style_all(o);lv_obj_set_pos(o,x,y);lv_obj_set_size(o,w,h);lv_obj_clear_flag(o,LV_OBJ_FLAG_SCROLLABLE);return o;}
static lv_obj_t*label(lv_obj_t*p,const char*t,const lv_font_t*f,lv_color_t c){lv_obj_t*l=lv_label_create(p);lv_label_set_long_mode(l,LV_LABEL_LONG_CLIP);lv_obj_set_width(l,LV_PCT(100));lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);lv_obj_set_style_text_font(l,f,0);lv_obj_set_style_text_color(l,c,0);lv_label_set_text(l,t?t:"");return l;}
static void pts_del(lv_event_t*e){void*p=lv_event_get_user_data(e);if(p)free(p);}static void line(lv_obj_t*p,int x1,int y1,int x2,int y2,int w){lv_point_precise_t*pts=malloc(sizeof(lv_point_precise_t)*2);if(!pts)return;pts[0].x=x1;pts[0].y=y1;pts[1].x=x2;pts[1].y=y2;lv_obj_t*l=lv_line_create(p);lv_obj_remove_style_all(l);lv_line_set_points(l,pts,2);lv_obj_set_style_line_color(l,WHITE,0);lv_obj_set_style_line_width(l,w,0);lv_obj_set_style_line_rounded(l,true,0);lv_obj_add_event_cb(l,pts_del,LV_EVENT_DELETE,pts);}
static lv_obj_t*button(lv_obj_t*p,int x,int y,int w,int h,const char*t){lv_obj_t*b=obj(p,x,y,w,h);lv_obj_set_style_bg_color(b,PANEL,0);lv_obj_set_style_bg_opa(b,LV_OPA_COVER,0);lv_obj_set_style_border_width(b,1,0);lv_obj_set_style_border_color(b,WHITE,0);lv_obj_set_style_border_opa(b,LV_OPA_COVER,0);lv_obj_set_style_radius(b,6,0);lv_obj_add_flag(b,LV_OBJ_FLAG_CLICKABLE);lv_obj_t*l=label(b,t,&font_cn_24,WHITE);lv_obj_center(l);lv_obj_add_flag(l,LV_OBJ_FLAG_CLICKABLE);lv_obj_add_flag(l,LV_OBJ_FLAG_EVENT_BUBBLE);return b;}
static void add_click(lv_obj_t*o,lv_event_cb_t cb,void*ud){lv_obj_add_event_cb(o,cb,LV_EVENT_CLICKED,ud);uint32_t n=lv_obj_get_child_count(o);for(uint32_t i=0;i<n;i++){lv_obj_t*c=lv_obj_get_child(o,i);lv_obj_add_flag(c,LV_OBJ_FLAG_CLICKABLE);lv_obj_add_flag(c,LV_OBJ_FLAG_EVENT_BUBBLE);}}
static void back_icon(lv_obj_t*p){line(p,20,8,10,16,3);line(p,10,16,20,24,3);}static void page_back(lv_obj_t*p,lv_event_cb_t cb){lv_obj_t*b=button(p,284,4,32,32,"");add_click(b,cb,NULL);back_icon(b);}static void clock_async(void*ud){(void)ud;ui_navigate_to_clock();}static void menu_back(lv_event_t*e){if(lv_event_get_code(e)==LV_EVENT_CLICKED)lv_async_call(clock_async,NULL);}static void stub_back(lv_event_t*e){if(lv_event_get_code(e)==LV_EVENT_CLICKED)lv_async_call(menu_create_async,NULL);}static void settings_back(lv_event_t*e){if(lv_event_get_code(e)==LV_EVENT_CLICKED)lv_async_call(menu_create_async,NULL);}

void ui_navigate_to_clock(void)
{
    /* Already on clock: skip rebuild (timer refreshes lock). Avoid nested LVGL lock. */
    if (ui_clock_is_active()) {
        return;
    }
    lv_obj_t *scr = lv_screen_active();
    lv_obj_clean(scr);
    ui_clock_create(scr);
}
static bool weather_alive(void){return wt.root&&lv_obj_is_valid(wt.root);}static const char*weather_day_name(uint8_t d){static const char*n[]={"\xE6\x98\xA8\xE5\xA4\xA9","\xE4\xBB\x8A\xE5\xA4\xA9","\xE6\x98\x8E\xE5\xA4\xA9"};return n[d<3?d:1];}
static void weather_city_text(char*b,size_t n){double lat=0,lon=0;app_weather_get_location(&lat,&lon);double a=lat-36.3894,c=lon-120.4471;if(a<0)a=-a;if(c<0)c=-c;if(a<0.02&&c<0.02)snprintf(b,n,"\xE5\x8D\xB3\xE5\xA2\xA8");else snprintf(b,n,"%.4f, %.4f",lat,lon);}static void weather_set_status(const char*s){if(weather_alive()&&wt.status_label)lv_label_set_text(wt.status_label,s?s:"");}
static void weather_format_update_hm(const char *updated_at, char *out, size_t out_size)
{
    unsigned hour = 0;
    unsigned minute = 0;
    const char *p;

    if (out == NULL || out_size == 0) {
        return;
    }
    out[0] = '\0';
    if (updated_at == NULL || updated_at[0] == '\0') {
        return;
    }
    p = strchr(updated_at, 'T');
    if (p == NULL) {
        p = strrchr(updated_at, ' ');
    }
    if (p != NULL && sscanf(p + 1, "%u:%u", &hour, &minute) == 2) {
        snprintf(out, out_size, "%02u:%02u", hour % 24U, minute % 60U);
        return;
    }
    if (sscanf(updated_at, "%u:%u", &hour, &minute) == 2) {
        snprintf(out, out_size, "%02u:%02u", hour % 24U, minute % 60U);
    }
}
static void weather_set_page(uint8_t p){wt.page=p?1:0;if(!weather_alive())return;for(uint8_t i=0;i<2;i++)if(wt.page_box[i]){if(i==wt.page)lv_obj_remove_flag(wt.page_box[i],LV_OBJ_FLAG_HIDDEN);else lv_obj_add_flag(wt.page_box[i],LV_OBJ_FLAG_HIDDEN);}}
static void weather_refresh_view(void){if(!weather_alive())return;app_weather_data_t data;app_weather_get(&data);char b[96],city[40],hm[8];weather_city_text(city,sizeof(city));if(wt.city_label){snprintf(b,sizeof(b),"城市: %s",city);lv_label_set_text(wt.city_label,b);}uint8_t day=wt.day<APP_WEATHER_DAYS?wt.day:1;const app_weather_day_t*d=&data.days[day];if(wt.summary_label){if(d->valid)snprintf(b,sizeof(b),"%s %s %d/%dC",weather_day_name(day),d->text,d->temperature_min_c,d->temperature_max_c);else if(data.valid)snprintf(b,sizeof(b),"%s %dC %u%%",data.text,data.temperature_c,data.humidity_percent);else snprintf(b,sizeof(b),"No weather");lv_label_set_text(wt.summary_label,b);}if(wt.time_label){weather_format_update_hm(data.updated_at,hm,sizeof(hm));lv_label_set_text(wt.time_label,hm[0]?hm:"--:--");}for(uint8_t i=0;i<3;i++)if(wt.day_btn[i]){bool s=i==day;lv_obj_set_style_bg_color(wt.day_btn[i],s?CENTER:PANEL,0);lv_obj_set_style_border_color(wt.day_btn[i],s?ACCENT:DIM,0);lv_obj_set_style_border_width(wt.day_btn[i],s?2:1,0);}if(wt.lat_label)lv_label_set_text(wt.lat_label,wt.lat);if(wt.lon_label)lv_label_set_text(wt.lon_label,wt.lon);for(uint8_t i=0;i<2;i++)if(wt.field_box[i]){bool s=wt.field==i;lv_obj_set_style_border_color(wt.field_box[i],s?ACCENT:WHITE,0);lv_obj_set_style_border_width(wt.field_box[i],s?2:1,0);}}
static void weather_select_cb(lv_event_t*e){if(lv_event_get_code(e)!=LV_EVENT_CLICKED)return;wt.field=(uint8_t)(uintptr_t)lv_event_get_user_data(e);weather_refresh_view();}static void weather_day_cb(lv_event_t*e){if(lv_event_get_code(e)!=LV_EVENT_CLICKED)return;wt.day=(uint8_t)(uintptr_t)lv_event_get_user_data(e);weather_refresh_view();}
static void weather_done(void*ud){(void)ud;if(!weather_alive())return;weather_set_status(wt.last_err==ESP_OK?"Updated":"Failed");weather_refresh_view();}static void weather_task(void*arg){(void)arg;wt.last_err=app_weather_fetch_now();lv_async_call(weather_done,NULL);vTaskDelete(NULL);}static void weather_start_fetch(void){weather_set_status("Updating");if(xTaskCreate(weather_task,"weather_ui",WEATHER_FETCH_TASK_STACK,NULL,tskIDLE_PRIORITY+1,NULL)!=pdPASS)weather_set_status("Task fail");}static void weather_fetch_cb(lv_event_t*e){if(lv_event_get_code(e)==LV_EVENT_CLICKED)weather_start_fetch();}
static void weather_save_cb(lv_event_t*e){if(e&&lv_event_get_code(e)!=LV_EVENT_CLICKED)return;esp_err_t ret=app_weather_set_location(atof(wt.lat),atof(wt.lon));if(ret!=ESP_OK){weather_set_status("Bad coord");return;}weather_set_status("Saved");weather_start_fetch();}
static lv_obj_t*weather_key_button(lv_obj_t*p,int x,int y,int w,const char*t){lv_obj_t*b=obj(p,x,y,w,24);lv_obj_set_style_bg_color(b,PANEL,0);lv_obj_set_style_bg_opa(b,LV_OPA_COVER,0);lv_obj_set_style_border_width(b,1,0);lv_obj_set_style_border_color(b,DIM,0);lv_obj_set_style_radius(b,4,0);lv_obj_add_flag(b,LV_OBJ_FLAG_CLICKABLE);lv_obj_t*l=label(b,t,LV_FONT_DEFAULT,WHITE);lv_obj_center(l);lv_obj_add_flag(l,LV_OBJ_FLAG_CLICKABLE);lv_obj_add_flag(l,LV_OBJ_FLAG_EVENT_BUBBLE);return b;}static void weather_key_cb(lv_event_t*e){if(lv_event_get_code(e)!=LV_EVENT_CLICKED)return;const char*k=(const char*)lv_event_get_user_data(e);char*dst=wt.field==0?wt.lat:wt.lon;size_t len=strlen(dst);if(strcmp(k,"LAT")==0){wt.field=0;weather_refresh_view();return;}if(strcmp(k,"LON")==0){wt.field=1;weather_refresh_view();return;}if(strcmp(k,"<")==0){if(len>0)dst[len-1]='\0';weather_refresh_view();return;}if(strcmp(k,"CLR")==0){dst[0]='\0';weather_refresh_view();return;}if(strcmp(k,"SAVE")==0){weather_save_cb(NULL);return;}if(strcmp(k,"GET")==0){weather_start_fetch();return;}if(len+strlen(k)<sizeof(wt.lat)){strcat(dst,k);weather_refresh_view();}}static void weather_add_key(lv_obj_t*p,int x,int y,int w,const char*t){lv_obj_t*b=weather_key_button(p,x,y,w,t);add_click(b,weather_key_cb,(void*)t);}static void weather_keyboard(lv_obj_t*p){const char*nums[]={"1","2","3","4","5","6","7","8","9","0"};for(uint8_t i=0;i<10;i++)weather_add_key(p,5+(int)i*31,0,28,nums[i]);weather_add_key(p,20,30,42,"-");weather_add_key(p,68,30,42,".");weather_add_key(p,116,30,42,"<");weather_add_key(p,164,30,50,"CLR");weather_add_key(p,220,30,42,"LAT");weather_add_key(p,268,30,42,"LON");weather_add_key(p,58,60,84,"SAVE");weather_add_key(p,178,60,84,"GET");}
static void weather_pointer(lv_event_t*e){lv_event_code_t c=lv_event_get_code(e);lv_indev_t*i=lv_indev_active();if(!i||!weather_alive())return;if(c==LV_EVENT_PRESSED){lv_indev_get_point(i,&wt.press);wt.last=wt.press;wt.pressed=true;}else if(c==LV_EVENT_PRESSING&&wt.pressed){lv_indev_get_point(i,&wt.last);}else if(c==LV_EVENT_RELEASED&&wt.pressed){lv_point_t p;lv_indev_get_point(i,&p);if(p.x==wt.press.x&&p.y==wt.press.y)p=wt.last;int dx=p.x-wt.press.x,dy=p.y-wt.press.y;if(dy<0)dy=-dy;wt.pressed=false;if(dy>SWIPE_Y)return;if(dx<-SWIPE_X&&wt.page==0){weather_set_page(1);weather_refresh_view();}else if(dx>SWIPE_X&&wt.page==1){weather_set_page(0);weather_refresh_view();}}}
static void bind_weather_tree(lv_obj_t*o){lv_obj_add_flag(o,LV_OBJ_FLAG_CLICKABLE);lv_obj_add_event_cb(o,weather_pointer,LV_EVENT_PRESSED,NULL);lv_obj_add_event_cb(o,weather_pointer,LV_EVENT_PRESSING,NULL);lv_obj_add_event_cb(o,weather_pointer,LV_EVENT_RELEASED,NULL);uint32_t n=lv_obj_get_child_count(o);for(uint32_t i=0;i<n;i++)bind_weather_tree(lv_obj_get_child(o,i));}
static void weather_create(void){lv_obj_t*scr=lv_screen_active();lv_obj_clean(scr);memset(&wt,0,sizeof(wt));wt.day=1;double lat=0,lon=0;app_weather_get_location(&lat,&lon);snprintf(wt.lat,sizeof(wt.lat),"%.4f",lat);snprintf(wt.lon,sizeof(wt.lon),"%.4f",lon);lv_obj_t*r=obj(scr,0,0,W,H);wt.root=r;lv_obj_set_style_bg_color(r,BG,0);lv_obj_set_style_bg_opa(r,LV_OPA_COVER,0);lv_obj_t*t=label(r,"\xE5\xA4\xA9\xE6\xB0\x94",&font_cn_24,WHITE);lv_obj_align(t,LV_ALIGN_TOP_MID,0,8);page_back(r,stub_back);lv_obj_t*p0=obj(r,0,38,320,202);wt.page_box[0]=p0;lv_obj_set_style_bg_color(p0,BG,0);lv_obj_set_style_bg_opa(p0,LV_OPA_COVER,0);wt.city_label=label(p0,"",&font_cn_24,ACCENT);lv_obj_set_style_text_align(wt.city_label,LV_TEXT_ALIGN_LEFT,0);lv_obj_set_pos(wt.city_label,8,10);lv_obj_set_width(wt.city_label,200);wt.time_label=label(p0,"",&font_cn_24,DIM);lv_obj_set_style_text_align(wt.time_label,LV_TEXT_ALIGN_RIGHT,0);lv_obj_set_pos(wt.time_label,210,10);lv_obj_set_width(wt.time_label,100);wt.summary_label=label(p0,"",&font_cn_24,WHITE);lv_obj_set_pos(wt.summary_label,0,50);for(uint8_t i=0;i<3;i++){lv_obj_t*b=button(p0,20+(int)i*100,120,80,30,weather_day_name(i));wt.day_btn[i]=b;add_click(b,weather_day_cb,(void*)(uintptr_t)i);}lv_obj_t*get0=button(p0,110,160,100,28,"GET");add_click(get0,weather_fetch_cb,NULL);lv_obj_t*p1=obj(r,0,38,320,202);wt.page_box[1]=p1;lv_obj_set_style_bg_color(p1,BG,0);lv_obj_set_style_bg_opa(p1,LV_OPA_COVER,0);lv_obj_t*ct=label(p1,"\xE5\x88\x87\xE6\x8D\xA2\xE5\x9F\x8E\xE5\xB8\x82",&font_cn_24,WHITE);lv_obj_set_pos(ct,0,0);const char*names[]={"LAT","LON"};for(uint8_t i=0;i<2;i++){lv_obj_t*box=obj(p1,8+(int)i*156,34,148,34);wt.field_box[i]=box;lv_obj_set_style_bg_color(box,PANEL,0);lv_obj_set_style_bg_opa(box,LV_OPA_COVER,0);lv_obj_set_style_border_width(box,1,0);lv_obj_set_style_border_color(box,WHITE,0);lv_obj_set_style_radius(box,5,0);lv_obj_add_flag(box,LV_OBJ_FLAG_CLICKABLE);lv_obj_add_event_cb(box,weather_select_cb,LV_EVENT_CLICKED,(void*)(uintptr_t)i);lv_obj_t*n=label(box,names[i],LV_FONT_DEFAULT,DIM);lv_obj_set_pos(n,4,2);lv_obj_set_width(n,36);lv_obj_set_style_text_align(n,LV_TEXT_ALIGN_LEFT,0);lv_obj_t*v=label(box,"",LV_FONT_DEFAULT,WHITE);if(i==0)wt.lat_label=v;else wt.lon_label=v;lv_obj_set_pos(v,42,10);lv_obj_set_width(v,98);lv_obj_set_style_text_align(v,LV_TEXT_ALIGN_LEFT,0);}lv_obj_t*save=button(p1,18,76,72,28,"SAVE");add_click(save,weather_save_cb,NULL);lv_obj_t*get=button(p1,106,76,72,28,"GET");add_click(get,weather_fetch_cb,NULL);wt.status_label=label(p1,"",LV_FONT_DEFAULT,DIM);lv_obj_set_pos(wt.status_label,190,82);lv_obj_set_width(wt.status_label,112);lv_obj_t*kb=obj(p1,0,110,320,92);lv_obj_set_style_bg_color(kb,BG,0);lv_obj_set_style_bg_opa(kb,LV_OPA_COVER,0);weather_keyboard(kb);bind_weather_tree(p0);bind_weather_tree(p1);weather_set_page(0);weather_refresh_view();weather_set_status("Ready");}
static bool wifi_alive(void){return wf.root&&lv_obj_is_valid(wf.root);}static void wifi_set_status(const char*s){if(wifi_alive()&&wf.status_label)lv_label_set_text(wf.status_label,s?s:"");}static void wifi_status_timer_cb(lv_timer_t*t){(void)t;if(wifi_alive()&&app_wifi_is_sta_connected())wifi_set_status("已连接");}static void wifi_root_delete_cb(lv_event_t*e){(void)e;if(wf.status_timer){lv_timer_delete(wf.status_timer);wf.status_timer=NULL;}}static const char*wifi_auth_text(wifi_auth_mode_t a){return a==WIFI_AUTH_OPEN?"OPEN":"LOCK";}static uint8_t wifi_page_count(void){uint8_t pages=(uint8_t)((wf.count+WIFI_PAGE_SIZE-1)/WIFI_PAGE_SIZE);return pages?pages:1;}
static void wifi_refresh_rows(void){if(!wifi_alive())return;char b[96];uint8_t pages=wifi_page_count();if(wf.page>=pages)wf.page=pages-1;for(uint8_t row=0;row<WIFI_PAGE_SIZE;row++){if(!wf.row[row])continue;uint16_t idx=(uint16_t)wf.page*WIFI_PAGE_SIZE+row;bool shown=idx<wf.count;if(shown)lv_obj_remove_flag(wf.row[row],LV_OBJ_FLAG_HIDDEN);else lv_obj_add_flag(wf.row[row],LV_OBJ_FLAG_HIDDEN);if(!shown)continue;snprintf(b,sizeof(b),"%s",wf.ap[idx].ssid);if(wf.row_label[row])lv_label_set_text(wf.row_label[row],b);bool sel=wf.selected==(int8_t)idx;lv_obj_set_style_bg_color(wf.row[row],sel?CENTER:PANEL,0);lv_obj_set_style_border_color(wf.row[row],sel?ACCENT:DIM,0);lv_obj_set_style_border_width(wf.row[row],sel?2:1,0);}if(wf.page_label){snprintf(b,sizeof(b),"%u/%u",(unsigned)wf.page+1U,(unsigned)pages);lv_label_set_text(wf.page_label,b);}if(wf.ssid_label){if(wf.selected>=0&&wf.selected<(int8_t)wf.count){snprintf(b,sizeof(b),"%s %dd %s",wf.ap[wf.selected].ssid,(int)wf.ap[wf.selected].rssi,wifi_auth_text(wf.ap[wf.selected].authmode));lv_label_set_text(wf.ssid_label,b);}else lv_label_set_text(wf.ssid_label,"Select WiFi");}}
static void wifi_scan_done(void *ud)
{
    (void)ud;
    wf.scanning = false;
    if (!wifi_alive()) {
        return;
    }
    wifi_refresh_rows();
    if (wf.last_err == ESP_OK) {
        wifi_set_status(wf.count ? "扫描完成" : "无WiFi");
    } else {
        char b[48];
        snprintf(b, sizeof(b), "扫描失败:%s", esp_err_to_name(wf.last_err));
        wifi_set_status(b);
    }
}

static void wifi_scan_task(void *arg)
{
    (void)arg;
    wf.count = 0;
    wf.selected = -1;
    wf.page = 0;
    wf.last_err = app_wifi_scan(wf.ap, APP_WIFI_SCAN_MAX_AP, &wf.count);
    lv_async_call(wifi_scan_done, NULL);
    vTaskDelete(NULL);
}

static void wifi_start_scan(void)
{
    BaseType_t ok = pdFAIL;

    if (wf.scanning) {
        return;
    }
    wf.scanning = true;
    wf.selected = -1;
    wf.page = 0;
    wifi_refresh_rows();
    wifi_set_status("扫描中...");

#if CONFIG_SPIRAM_ALLOW_STACK_EXTERNAL_MEMORY
    ok = xTaskCreatePinnedToCoreWithCaps(wifi_scan_task,
                                         "wifi_scan",
                                         WIFI_SCAN_TASK_STACK,
                                         NULL,
                                         tskIDLE_PRIORITY + 1,
                                         NULL,
                                         tskNO_AFFINITY,
                                         MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#endif
    if (ok != pdPASS) {
        ok = xTaskCreate(wifi_scan_task,
                         "wifi_scan",
                         WIFI_SCAN_TASK_STACK,
                         NULL,
                         tskIDLE_PRIORITY + 1,
                         NULL);
    }
    if (ok != pdPASS) {
        wf.scanning = false;
        wifi_set_status("扫描失败:NO_MEM");
    }
}

static void wifi_scan_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        wifi_start_scan();
    }
}
static void wifi_page_cb(lv_event_t*e){if(lv_event_get_code(e)!=LV_EVENT_CLICKED)return;int d=(int)(intptr_t)lv_event_get_user_data(e);uint8_t pages=wifi_page_count();if(d<0){if(wf.page>0)wf.page--;else wf.page=pages-1;}else{wf.page++;if(wf.page>=pages)wf.page=0;}wifi_refresh_rows();}static void wifi_select_cb(lv_event_t*e){if(lv_event_get_code(e)!=LV_EVENT_CLICKED)return;uint8_t row=(uint8_t)(uintptr_t)lv_event_get_user_data(e);uint16_t idx=(uint16_t)wf.page*WIFI_PAGE_SIZE+row;if(idx>=wf.count)return;wf.selected=(int8_t)idx;wifi_refresh_rows();if(wf.password)lv_textarea_set_text(wf.password,"");}
static void wifi_conn_done(void*ud){(void)ud;if(wifi_alive())wifi_set_status(wf.last_err==ESP_OK?"连接中...":"连接失败");}static void wifi_conn_task(void*arg){(void)arg;wf.last_err=app_wifi_connect_sta(wf.ssid,wf.pass);lv_async_call(wifi_conn_done,NULL);vTaskDelete(NULL);}static void wifi_connect_cb(lv_event_t*e){if(lv_event_get_code(e)!=LV_EVENT_CLICKED)return;if(wf.selected<0||wf.selected>=(int8_t)wf.count){wifi_set_status("请选择WiFi");return;}snprintf(wf.ssid,sizeof(wf.ssid),"%s",wf.ap[wf.selected].ssid);const char*pwd=wf.password?lv_textarea_get_text(wf.password):"";snprintf(wf.pass,sizeof(wf.pass),"%s",pwd?pwd:"");wifi_set_status("连接中...");if(xTaskCreate(wifi_conn_task,"wifi_conn",WIFI_CONNECT_TASK_STACK,NULL,tskIDLE_PRIORITY+1,NULL)!=pdPASS)wifi_set_status("连接失败");}
static lv_obj_t*wifi_key_button(lv_obj_t*p,int x,int y,int w,const char*t){lv_obj_t*b=obj(p,x,y,w,22);lv_obj_set_style_bg_color(b,PANEL,0);lv_obj_set_style_bg_opa(b,LV_OPA_COVER,0);lv_obj_set_style_border_width(b,1,0);lv_obj_set_style_border_color(b,DIM,0);lv_obj_set_style_radius(b,4,0);lv_obj_add_flag(b,LV_OBJ_FLAG_CLICKABLE);lv_obj_t*l=label(b,t,LV_FONT_DEFAULT,WHITE);lv_obj_center(l);lv_obj_add_flag(l,LV_OBJ_FLAG_CLICKABLE);lv_obj_add_flag(l,LV_OBJ_FLAG_EVENT_BUBBLE);return b;}static void wifi_keyboard_build(lv_obj_t*p);static void wifi_key_cb(lv_event_t*e){if(lv_event_get_code(e)!=LV_EVENT_CLICKED||!wf.password)return;const char*k=(const char*)lv_event_get_user_data(e);if(strcmp(k,"<")==0){lv_textarea_delete_char(wf.password);return;}if(strcmp(k,"CLR")==0){lv_textarea_set_text(wf.password,"");return;}if(strcmp(k,"ab")==0){wf.key_mode=0;lv_obj_clean(wf.keyboard);wifi_keyboard_build(wf.keyboard);return;}if(strcmp(k,"Aa")==0){wf.key_mode=1;lv_obj_clean(wf.keyboard);wifi_keyboard_build(wf.keyboard);return;}if(strcmp(k,"12")==0){wf.key_mode=2;lv_obj_clean(wf.keyboard);wifi_keyboard_build(wf.keyboard);return;}if(strcmp(k,"SP")==0){lv_textarea_add_text(wf.password," ");return;}lv_textarea_add_text(wf.password,k);}static void wifi_keyboard_add_row(lv_obj_t*p,const char*const*keys,uint8_t count,int y){int w=28,g=3,x=(320-(int)count*w-(int)(count-1)*g)/2;for(uint8_t i=0;i<count;i++){lv_obj_t*b=wifi_key_button(p,x+(int)i*(w+g),y,w,keys[i]);add_click(b,wifi_key_cb,(void*)keys[i]);}}
static void wifi_keyboard_build(lv_obj_t*p){static const char*const lower1[]={"q","w","e","r","t","y","u","i","o","p"};static const char*const lower2[]={"a","s","d","f","g","h","j","k","l","<"};static const char*const lower3[]={"12","Aa","z","x","c","v","b","n","m","CLR"};static const char*const upper1[]={"Q","W","E","R","T","Y","U","I","O","P"};static const char*const upper2[]={"A","S","D","F","G","H","J","K","L","<"};static const char*const upper3[]={"12","ab","Z","X","C","V","B","N","M","CLR"};static const char*const num1[]={"1","2","3","4","5","6","7","8","9","0"};static const char*const num2[]={"-","_","@","#",".","/","?","!","<","+"};static const char*const num3[]={"ab","Aa","~","$","%","&","*","=","SP","CLR"};if(wf.key_mode==1){wifi_keyboard_add_row(p,upper1,10,2);wifi_keyboard_add_row(p,upper2,10,28);wifi_keyboard_add_row(p,upper3,10,54);}else if(wf.key_mode==2){wifi_keyboard_add_row(p,num1,10,2);wifi_keyboard_add_row(p,num2,10,28);wifi_keyboard_add_row(p,num3,10,54);}else{wifi_keyboard_add_row(p,lower1,10,2);wifi_keyboard_add_row(p,lower2,10,28);wifi_keyboard_add_row(p,lower3,10,54);}}
static void wifi_back_cb(lv_event_t*e){if(lv_event_get_code(e)==LV_EVENT_CLICKED)lv_async_call(settings_create_async,NULL);}static void wifi_entry(lv_event_t*e){if(lv_event_get_code(e)==LV_EVENT_CLICKED)lv_async_call(wifi_settings_create_async,NULL);}static void wifi_settings_create(void){uint8_t keep=wf.key_mode;lv_obj_t*scr=lv_screen_active();lv_obj_clean(scr);memset(&wf,0,sizeof(wf));wf.selected=-1;wf.key_mode=keep;lv_obj_t*r=obj(scr,0,0,W,H);wf.root=r;lv_obj_add_event_cb(r,wifi_root_delete_cb,LV_EVENT_DELETE,NULL);lv_obj_set_style_bg_color(r,BG,0);lv_obj_set_style_bg_opa(r,LV_OPA_COVER,0);lv_obj_t*t=label(r,"WiFi\xE8\xAE\xBE\xE7\xBD\xAE",&font_cn_24,WHITE);lv_obj_align(t,LV_ALIGN_TOP_MID,0,8);page_back(r,wifi_back_cb);lv_obj_t*scan=button(r,6,4,76,30,"扫描");add_click(scan,wifi_scan_cb,NULL);for(uint8_t row=0;row<WIFI_PAGE_SIZE;row++){lv_obj_t*ro=obj(r,8,42+(int)row*30,148,26);wf.row[row]=ro;lv_obj_set_style_bg_color(ro,PANEL,0);lv_obj_set_style_bg_opa(ro,LV_OPA_COVER,0);lv_obj_set_style_border_width(ro,1,0);lv_obj_set_style_border_color(ro,DIM,0);lv_obj_set_style_radius(ro,5,0);lv_obj_add_flag(ro,LV_OBJ_FLAG_CLICKABLE);lv_obj_add_event_cb(ro,wifi_select_cb,LV_EVENT_CLICKED,(void*)(uintptr_t)row);lv_obj_t*rl=label(ro,"",LV_FONT_DEFAULT,WHITE);wf.row_label[row]=rl;lv_obj_set_style_text_align(rl,LV_TEXT_ALIGN_LEFT,0);lv_obj_set_pos(rl,6,6);lv_obj_set_width(rl,136);lv_obj_add_flag(ro,LV_OBJ_FLAG_HIDDEN);}lv_obj_t*prev=button(r,8,128,42,24,"<");add_click(prev,wifi_page_cb,(void*)(intptr_t)-1);wf.page_label=label(r,"1/1",LV_FONT_DEFAULT,DIM);lv_obj_set_pos(wf.page_label,54,132);lv_obj_set_width(wf.page_label,56);lv_obj_t*next=button(r,112,128,42,24,">");add_click(next,wifi_page_cb,(void*)(intptr_t)1);wf.ssid_label=label(r,"Select WiFi",LV_FONT_DEFAULT,WHITE);lv_obj_set_style_text_align(wf.ssid_label,LV_TEXT_ALIGN_LEFT,0);lv_obj_set_pos(wf.ssid_label,166,42);lv_obj_set_width(wf.ssid_label,146);wf.password=lv_textarea_create(r);lv_obj_set_pos(wf.password,166,66);lv_obj_set_size(wf.password,146,30);lv_textarea_set_one_line(wf.password,true);lv_textarea_set_password_mode(wf.password,true);lv_textarea_set_max_length(wf.password,64);lv_textarea_set_placeholder_text(wf.password,"Password");lv_obj_set_style_bg_color(wf.password,PANEL,0);lv_obj_set_style_bg_opa(wf.password,LV_OPA_COVER,0);lv_obj_set_style_border_width(wf.password,1,0);lv_obj_set_style_border_color(wf.password,WHITE,0);lv_obj_set_style_text_color(wf.password,WHITE,0);lv_obj_t*conn=button(r,166,100,146,28,"连接");add_click(conn,wifi_connect_cb,NULL);wf.status_label=label(r,"",&font_cn_24,DIM);lv_obj_set_style_text_align(wf.status_label,LV_TEXT_ALIGN_LEFT,0);lv_obj_set_pos(wf.status_label,166,132);lv_obj_set_width(wf.status_label,146);wf.keyboard=obj(r,0,160,320,80);lv_obj_set_style_bg_color(wf.keyboard,BG,0);lv_obj_set_style_bg_opa(wf.keyboard,LV_OPA_COVER,0);wifi_keyboard_build(wf.keyboard);wf.status_timer=lv_timer_create(wifi_status_timer_cb,500,NULL);wifi_refresh_rows();wifi_set_status(app_wifi_is_sta_connected()?"已连接":"点击扫描");}
static uint8_t alarm_h, alarm_m, alarm_sel, time_h, time_m, time_s, time_mon, time_day, time_page;
static uint16_t time_year;
static uint16_t alarm_track = CLOCK_ALARM_TRACK_DEFAULT;
static bool time_use_24h;
static bool alarm_en;
static lv_obj_t *alarm_row[CLOCK_ALARM_MAX], *alarm_row_label[CLOCK_ALARM_MAX], *alarm_time_label, *alarm_state_label, *alarm_music_label, *time_label_obj, *time_date_label, *time_weekday_label, *time_status_label, *time_root, *time_page_box[2], *time_arrow_l, *time_arrow_r;
static bool time_pressed;
static lv_point_t time_press, time_last;

static void alarm_create(void);
static void events_create(void);
static void time_settings_create(void);
static void alarm_create_async(void *ud){(void)ud;alarm_create();}
static void events_create_async(void *ud){(void)ud;events_create();}
static void time_settings_create_async(void *ud){(void)ud;time_settings_create();}
static void smoke_create(void);
static void smoke_create_async(void *ud){(void)ud;smoke_create();}

static lv_obj_t *smoke_root;
static lv_obj_t *smoke_value_label;
static lv_obj_t *smoke_hint_label;
static lv_timer_t *smoke_timer;

static bool smoke_alive(void){return smoke_root&&lv_obj_is_valid(smoke_root);}
static void smoke_refresh(void)
{
    char b[48];
    ui_clock_data_t data;

    if (!smoke_alive()) {
        return;
    }

    ui_clock_get_data(&data);
    if (smoke_value_label) {
        snprintf(b, sizeof(b), "%u", data.smoke_value);
        lv_label_set_text(smoke_value_label, b);
    }
    if (smoke_hint_label) {
        lv_label_set_text(smoke_hint_label, "\xE5\xBD\x93\xE5\x89\x8D\xE6\xB5\x93\xE5\xBA\xA6");
    }
}
static void smoke_timer_cb(lv_timer_t *t){(void)t;smoke_refresh();}
static void smoke_root_delete_cb(lv_event_t *e)
{
    (void)e;
    if (smoke_timer) {
        lv_timer_delete(smoke_timer);
        smoke_timer = NULL;
    }
    smoke_root = NULL;
    smoke_value_label = NULL;
    smoke_hint_label = NULL;
}
static void smoke_create(void)
{
    lv_obj_t *scr = lv_screen_active();
    lv_obj_clean(scr);
    smoke_root = NULL;
    smoke_value_label = NULL;
    smoke_hint_label = NULL;
    smoke_timer = NULL;

    lv_obj_t *r = obj(scr, 0, 0, W, H);
    smoke_root = r;
    lv_obj_add_event_cb(r, smoke_root_delete_cb, LV_EVENT_DELETE, NULL);
    lv_obj_set_style_bg_color(r, BG, 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);

    lv_obj_t *t = label(r, "\xE7\x83\x9F\xE9\x9B\xBE\xE6\xB5\x93\xE5\xBA\xA6", &font_cn_24, WHITE);
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 8);
    page_back(r, stub_back);

    smoke_hint_label = label(r, "", &font_cn_24, DIM);
    lv_obj_set_pos(smoke_hint_label, 0, 72);

    smoke_value_label = label(r, "0", &font_cn_24, ACCENT);
    lv_obj_set_pos(smoke_value_label, 0, 118);
    lv_obj_set_style_text_font(smoke_value_label, &font_cn_24, 0);

    smoke_timer = lv_timer_create(smoke_timer_cb, 500, NULL);
    smoke_refresh();
}
static void smoke_entry_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        lv_async_call(smoke_create_async, NULL);
    }
}

static void alarm_load_selected(void)
{
    clock_alarm_get_at(alarm_sel, &alarm_h, &alarm_m, &alarm_en);
    alarm_track = clock_alarm_get_track_at(alarm_sel);
}

static bool alarm_is_24h(void)
{
    ui_clock_data_t data;
    ui_clock_get_data(&data);
    return data.use_24h;
}

static void alarm_format_time(char *buf, size_t buf_size, uint8_t hour, uint8_t minute, bool use_24h)
{
    if (use_24h) {
        snprintf(buf, buf_size, "%02u:%02u", hour, minute);
        return;
    }

    uint8_t display_hour = (uint8_t)(hour % 12);
    if (display_hour == 0) {
        display_hour = 12;
    }
    snprintf(buf,
             buf_size,
             "%s %02u:%02u",
             hour < 12 ? "AM" : "PM",
             display_hour,
             minute);
}

static void alarm_refresh(void)
{
    char b[48];
    bool use_24h = alarm_is_24h();

    for (uint8_t i = 0; i < CLOCK_ALARM_MAX; i++) {
        uint8_t h = 0, m = 0;
        bool en = false;
        char time_text[24];
        clock_alarm_get_at(i, &h, &m, &en);
        if (alarm_row_label[i]) {
            alarm_format_time(time_text, sizeof(time_text), h, m, use_24h);
            snprintf(b, sizeof(b), "%u %s %s", (unsigned)i + 1U, time_text, en ? "ON" : "OFF");
            lv_label_set_text(alarm_row_label[i], b);
        }
        if (alarm_row[i]) {
            bool s = i == alarm_sel;
            lv_obj_set_style_bg_color(alarm_row[i], s ? CENTER : PANEL, 0);
            lv_obj_set_style_border_color(alarm_row[i], s ? ACCENT : DIM, 0);
            lv_obj_set_style_border_width(alarm_row[i], s ? 2 : 1, 0);
        }
    }
    if (alarm_time_label) {
        alarm_format_time(b, sizeof(b), alarm_h, alarm_m, use_24h);
        lv_label_set_text(alarm_time_label, b);
    }
    if (alarm_state_label) {
        lv_label_set_text(alarm_state_label, alarm_en ? "\xE5\xBC\x80\xE5\x90\xAF" : "\xE5\x85\xB3\xE9\x97\xAD");
    }
    if (alarm_music_label) {
        snprintf(b, sizeof(b), "\xE9\x9F\xB3\xE4\xB9\x90 T%u", (unsigned)alarm_track);
        lv_label_set_text(alarm_music_label, b);
    }
}
static void alarm_select_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    alarm_sel = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    if (alarm_sel >= CLOCK_ALARM_MAX) {
        alarm_sel = 0;
    }
    alarm_load_selected();
    alarm_refresh();
}
static void alarm_adj_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    int d = (int)(intptr_t)lv_event_get_user_data(e);
    bool use_24h = alarm_is_24h();
    if (d == 100) {
        alarm_en = !alarm_en;
    } else if (d == 1) {
        if (use_24h) {
            alarm_h = (uint8_t)((alarm_h + 1) % 24);
        } else {
            bool pm = alarm_h >= 12;
            uint8_t h = (uint8_t)((alarm_h % 12 + 1) % 12);
            alarm_h = (uint8_t)(h + (pm ? 12 : 0));
        }
    } else if (d == -1) {
        if (use_24h) {
            alarm_h = (uint8_t)((alarm_h + 23) % 24);
        } else {
            bool pm = alarm_h >= 12;
            uint8_t h = (uint8_t)((alarm_h % 12 + 11) % 12);
            alarm_h = (uint8_t)(h + (pm ? 12 : 0));
        }
    } else if (d == 2) {
        alarm_m = (uint8_t)((alarm_m + 1) % 60);
    } else if (d == -2) {
        alarm_m = (uint8_t)((alarm_m + 59) % 60);
    } else if (d == 3) {
        if (alarm_track < CLOCK_ALARM_TRACK_MAX) {
            alarm_track++;
        }
    } else if (d == -3) {
        if (alarm_track > 1) {
            alarm_track--;
        }
    } else if (d == 101) {
        if (alarm_h >= 12) {
            alarm_h = (uint8_t)(alarm_h - 12);
        }
    } else if (d == 102) {
        if (alarm_h < 12) {
            alarm_h = (uint8_t)(alarm_h + 12);
        }
    }
    alarm_refresh();
}
static void alarm_save_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    clock_alarm_set_at(alarm_sel, alarm_h, alarm_m, alarm_en);
    clock_alarm_set_track_at(alarm_sel, alarm_track);
    alarm_refresh();
}
static void alarm_create(void)
{
    lv_obj_t *scr = lv_screen_active();
    lv_obj_clean(scr);
    memset(alarm_row, 0, sizeof(alarm_row));
    memset(alarm_row_label, 0, sizeof(alarm_row_label));
    alarm_time_label = NULL;
    alarm_state_label = NULL;
    alarm_music_label = NULL;
    if (alarm_sel >= CLOCK_ALARM_MAX) {
        alarm_sel = 0;
    }
    alarm_load_selected();

    lv_obj_t *r = obj(scr, 0, 0, W, H);
    lv_obj_set_style_bg_color(r, BG, 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
    lv_obj_t *t = label(r, "\xE9\x97\xB9\xE9\x92\x9F\xE5\x88\x97\xE8\xA1\xA8", &font_cn_24, WHITE);
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 8);
    page_back(r, stub_back);

    for (uint8_t i = 0; i < CLOCK_ALARM_MAX; i++) {
        lv_obj_t *row = obj(r, 8, 42 + (int)i * 31, 118, 27);
        alarm_row[i] = row;
        lv_obj_set_style_bg_color(row, PANEL, 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(row, 1, 0);
        lv_obj_set_style_border_color(row, DIM, 0);
        lv_obj_set_style_radius(row, 5, 0);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(row, alarm_select_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
        lv_obj_t *l = label(row, "", LV_FONT_DEFAULT, WHITE);
        alarm_row_label[i] = l;
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_LEFT, 0);
        lv_obj_set_pos(l, 6, 7);
        lv_obj_set_width(l, 106);
        lv_obj_add_flag(l, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(l, LV_OBJ_FLAG_EVENT_BUBBLE);
    }

    alarm_time_label = label(r, "00:00", &font_cn_24, ACCENT);
    lv_obj_set_pos(alarm_time_label, 136, 42);
    lv_obj_set_width(alarm_time_label, 176);

    alarm_state_label = label(r, "", &font_cn_24, WHITE);
    lv_obj_set_pos(alarm_state_label, 136, 70);
    lv_obj_set_width(alarm_state_label, 176);

    alarm_music_label = label(r, "", &font_cn_24, ACCENT);
    lv_obj_set_pos(alarm_music_label, 136, 98);
    lv_obj_set_width(alarm_music_label, 176);

    lv_obj_t *b = button(r, 136, 128, 36, 28, "T-");
    add_click(b, alarm_adj_cb, (void *)(intptr_t)-3);
    b = button(r, 176, 128, 36, 28, "T+");
    add_click(b, alarm_adj_cb, (void *)(intptr_t)3);
    b = button(r, 216, 128, 48, 28, "AM");
    add_click(b, alarm_adj_cb, (void *)(intptr_t)101);
    b = button(r, 268, 128, 48, 28, "PM");
    add_click(b, alarm_adj_cb, (void *)(intptr_t)102);

    b = button(r, 136, 162, 42, 28, "H-");
    add_click(b, alarm_adj_cb, (void *)(intptr_t)-1);
    b = button(r, 182, 162, 42, 28, "H+");
    add_click(b, alarm_adj_cb, (void *)(intptr_t)1);
    b = button(r, 228, 162, 42, 28, "M-");
    add_click(b, alarm_adj_cb, (void *)(intptr_t)-2);
    b = button(r, 274, 162, 42, 28, "M+");
    add_click(b, alarm_adj_cb, (void *)(intptr_t)2);

    b = button(r, 136, 194, 84, 28, "\xE5\xBC\x80\xE5\x85\xB3");
    add_click(b, alarm_adj_cb, (void *)(intptr_t)100);
    b = button(r, 232, 194, 84, 28, "\xE4\xBF\x9D\xE5\xAD\x98");
    add_click(b, alarm_save_cb, NULL);

    alarm_refresh();
}
#define EVENTS_PAGE_SIZE 4

typedef struct {
    lv_obj_t *root;
    lv_obj_t *list_box;
    lv_obj_t *detail_box;
    lv_obj_t *row[EVENTS_PAGE_SIZE];
    lv_obj_t *row_label[EVENTS_PAGE_SIZE];
    lv_obj_t *empty_label;
    lv_obj_t *page_label;
    lv_obj_t *hint_label;
    lv_obj_t *detail_time;
    lv_obj_t *detail_delete;
    lv_obj_t *detail_content;
    ui_event_item_t items[UI_EVENTS_MAX_COUNT];
    uint8_t count;
    uint8_t page;
    int8_t selected;
    bool detail_mode;
} events_ui_t;

static events_ui_t evui;

static bool events_alive(void)
{
    return evui.root != NULL && lv_obj_is_valid(evui.root);
}

static uint8_t events_page_count(void)
{
    uint8_t pages = (uint8_t)((evui.count + EVENTS_PAGE_SIZE - 1) / EVENTS_PAGE_SIZE);
    return pages ? pages : 1;
}

static void events_truncate_utf8(char *dst, size_t dst_size, const char *src, size_t max_chars)
{
    size_t chars = 0;
    size_t read_pos = 0;
    size_t write_pos = 0;

    if (dst == NULL || dst_size == 0) {
        return;
    }
    dst[0] = '\0';
    if (src == NULL) {
        return;
    }

    while (src[read_pos] != '\0' && write_pos + 1 < dst_size && chars < max_chars) {
        unsigned char ch = (unsigned char)src[read_pos];
        size_t char_len = 1;

        if ((ch & 0x80U) == 0) {
            char_len = 1;
        } else if ((ch & 0xE0U) == 0xC0U) {
            char_len = 2;
        } else if ((ch & 0xF0U) == 0xE0U) {
            char_len = 3;
        } else if ((ch & 0xF8U) == 0xF0U) {
            char_len = 4;
        } else {
            read_pos++;
            continue;
        }

        if (write_pos + char_len >= dst_size) {
            break;
        }
        for (size_t i = 0; i < char_len; i++) {
            if (src[read_pos + i] == '\0') {
                dst[write_pos] = '\0';
                return;
            }
            dst[write_pos + i] = src[read_pos + i];
        }
        read_pos += char_len;
        write_pos += char_len;
        chars++;
    }
    dst[write_pos] = '\0';
}

static void events_set_list_visible(bool list_visible)
{
    if (!events_alive()) {
        return;
    }
    if (evui.list_box) {
        if (list_visible) {
            lv_obj_remove_flag(evui.list_box, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(evui.list_box, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (evui.detail_box) {
        if (list_visible) {
            lv_obj_add_flag(evui.detail_box, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_remove_flag(evui.detail_box, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void events_show_detail(void)
{
    char time_buf[40];
    ui_event_item_t *item;

    if (!events_alive() || evui.selected < 0 || evui.selected >= (int8_t)evui.count) {
        if (evui.hint_label) {
            lv_label_set_text(evui.hint_label, "请先选择事件");
        }
        return;
    }

    item = &evui.items[evui.selected];
    snprintf(time_buf,
             sizeof(time_buf),
             "%04u-%02u-%02u %02u:%02u",
             item->year,
             item->month,
             item->day,
             item->hour,
             item->minute);
    if (evui.detail_time) {
        lv_label_set_text(evui.detail_time, time_buf);
    }
    if (evui.detail_content) {
        lv_label_set_text(evui.detail_content, item->content);
    }
    if (evui.hint_label) {
        lv_label_set_text(evui.hint_label, "");
    }
    evui.detail_mode = true;
    events_set_list_visible(false);
}

static void events_refresh(void)
{
    char buf[96];
    char content[40];
    uint8_t pages;

    if (!events_alive()) {
        return;
    }

    pages = events_page_count();
    if (evui.page >= pages) {
        evui.page = (uint8_t)(pages - 1);
    }
    if (evui.selected >= (int8_t)evui.count) {
        evui.selected = evui.count > 0 ? (int8_t)(evui.count - 1) : -1;
    }

    if (evui.empty_label) {
        if (evui.count == 0) {
            lv_obj_remove_flag(evui.empty_label, LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(evui.empty_label, "暂无未来事件");
        } else {
            lv_obj_add_flag(evui.empty_label, LV_OBJ_FLAG_HIDDEN);
        }
    }

    for (uint8_t row = 0; row < EVENTS_PAGE_SIZE; row++) {
        uint16_t idx = (uint16_t)evui.page * EVENTS_PAGE_SIZE + row;
        bool shown = idx < evui.count;

        if (!evui.row[row]) {
            continue;
        }
        if (shown) {
            lv_obj_remove_flag(evui.row[row], LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(evui.row[row], LV_OBJ_FLAG_HIDDEN);
            continue;
        }

        events_truncate_utf8(content, sizeof(content), evui.items[idx].content, 8);
        snprintf(buf,
                 sizeof(buf),
                 "%02u-%02u %02u:%02u %s",
                 evui.items[idx].month,
                 evui.items[idx].day,
                 evui.items[idx].hour,
                 evui.items[idx].minute,
                 content);
        if (evui.row_label[row]) {
            lv_label_set_text(evui.row_label[row], buf);
        }

        bool sel = evui.selected == (int8_t)idx;
        lv_obj_set_style_bg_color(evui.row[row], sel ? CENTER : PANEL, 0);
        lv_obj_set_style_border_color(evui.row[row], sel ? ACCENT : DIM, 0);
        lv_obj_set_style_border_width(evui.row[row], sel ? 2 : 1, 0);
    }

    if (evui.page_label) {
        snprintf(buf, sizeof(buf), "%u/%u", (unsigned)evui.page + 1U, (unsigned)pages);
        lv_label_set_text(evui.page_label, buf);
    }

    if (evui.detail_mode && evui.selected >= 0 && evui.selected < (int8_t)evui.count) {
        events_show_detail();
    }
}

static void events_select_cb(lv_event_t *e)
{
    uint8_t row;
    uint16_t idx;

    if (lv_event_get_code(e) != LV_EVENT_CLICKED || evui.detail_mode) {
        return;
    }
    row = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    idx = (uint16_t)evui.page * EVENTS_PAGE_SIZE + row;
    if (idx >= evui.count) {
        return;
    }
    evui.selected = (int8_t)idx;
    if (evui.hint_label) {
        lv_label_set_text(evui.hint_label, "");
    }
    events_refresh();
}

static void events_page_cb(lv_event_t *e)
{
    int dir;
    uint8_t pages;

    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    dir = (int)(intptr_t)lv_event_get_user_data(e);
    pages = events_page_count();
    if (dir < 0) {
        if (evui.page > 0) {
            evui.page--;
        } else {
            evui.page = (uint8_t)(pages - 1);
        }
    } else {
        evui.page++;
        if (evui.page >= pages) {
            evui.page = 0;
        }
    }
    if (evui.detail_mode) {
        evui.detail_mode = false;
        events_set_list_visible(true);
    }
    events_refresh();
}

static void events_confirm_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    events_show_detail();
}

static void events_delete_cb(lv_event_t *e)
{
    ui_event_item_t item;

    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    if (!evui.detail_mode || evui.selected < 0 || evui.selected >= (int8_t)evui.count) {
        return;
    }

    item = evui.items[evui.selected];
    if (!ui_events_remove(&item)) {
        if (evui.hint_label) {
            lv_label_set_text(evui.hint_label, "删除失败");
        }
        return;
    }

    evui.count = ui_events_get_upcoming(evui.items, UI_EVENTS_MAX_COUNT);
    evui.selected = -1;
    evui.detail_mode = false;
    events_set_list_visible(true);
    if (evui.hint_label) {
        lv_label_set_text(evui.hint_label, "已删除");
    }
    events_refresh();
}

static void events_back_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    if (evui.detail_mode) {
        evui.detail_mode = false;
        events_set_list_visible(true);
        if (evui.hint_label) {
            lv_label_set_text(evui.hint_label, "");
        }
        events_refresh();
        return;
    }
    lv_async_call(menu_create_async, NULL);
}

static void events_create(void)
{
    lv_obj_t *scr = lv_screen_active();
    lv_obj_t *r;
    lv_obj_t *title;
    lv_obj_t *btn;

    lv_obj_clean(scr);
    memset(&evui, 0, sizeof(evui));
    evui.selected = -1;
    evui.count = ui_events_get_upcoming(evui.items, UI_EVENTS_MAX_COUNT);

    r = obj(scr, 0, 0, W, H);
    evui.root = r;
    lv_obj_set_style_bg_color(r, BG, 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);

    title = label(r, "事件提醒", &font_cn_24, WHITE);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 6);

    evui.page_label = label(r, "1/1", LV_FONT_DEFAULT, DIM);
    lv_obj_set_pos(evui.page_label, 250, 10);
    lv_obj_set_width(evui.page_label, 60);

    evui.list_box = obj(r, 0, 36, 320, 160);
    lv_obj_set_style_bg_color(evui.list_box, BG, 0);
    lv_obj_set_style_bg_opa(evui.list_box, LV_OPA_COVER, 0);

    evui.empty_label = label(evui.list_box, "暂无未来事件", &font_cn_24, DIM);
    lv_obj_set_pos(evui.empty_label, 0, 56);

    for (uint8_t i = 0; i < EVENTS_PAGE_SIZE; i++) {
        lv_obj_t *row = obj(evui.list_box, 8, 4 + (int)i * 38, 304, 34);
        lv_obj_t *rl;

        evui.row[i] = row;
        lv_obj_set_style_bg_color(row, PANEL, 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(row, 1, 0);
        lv_obj_set_style_border_color(row, DIM, 0);
        lv_obj_set_style_radius(row, 5, 0);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(row, events_select_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);

        rl = label(row, "", &font_cn_24, WHITE);
        evui.row_label[i] = rl;
        lv_obj_set_style_text_align(rl, LV_TEXT_ALIGN_LEFT, 0);
        lv_obj_set_pos(rl, 8, 5);
        lv_obj_set_width(rl, 288);
        lv_obj_add_flag(rl, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(rl, LV_OBJ_FLAG_EVENT_BUBBLE);
        lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
    }

    evui.detail_box = obj(r, 0, 36, 320, 160);
    lv_obj_set_style_bg_color(evui.detail_box, BG, 0);
    lv_obj_set_style_bg_opa(evui.detail_box, LV_OPA_COVER, 0);
    lv_obj_add_flag(evui.detail_box, LV_OBJ_FLAG_HIDDEN);

    evui.detail_time = label(evui.detail_box, "", &font_cn_24, ACCENT);
    lv_obj_set_style_text_align(evui.detail_time, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_pos(evui.detail_time, 12, 8);
    lv_obj_set_width(evui.detail_time, 220);

    evui.detail_delete = button(evui.detail_box, 240, 4, 68, 30, "删除");
    add_click(evui.detail_delete, events_delete_cb, NULL);

    evui.detail_content = label(evui.detail_box, "", &font_cn_24, WHITE);
    lv_label_set_long_mode(evui.detail_content, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(evui.detail_content, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_pos(evui.detail_content, 12, 44);
    lv_obj_set_width(evui.detail_content, 296);
    lv_obj_set_height(evui.detail_content, 110);

    evui.hint_label = label(evui.list_box, "", &font_cn_24, ACCENT);
    lv_obj_set_pos(evui.hint_label, 8, 132);
    lv_obj_set_width(evui.hint_label, 288);

    /* Bottom: 上一页 | 确认 | 返回 | 下一页 */
    btn = button(r, 6, 206, 74, 30, "上一页");
    add_click(btn, events_page_cb, (void *)(intptr_t)-1);
    btn = button(r, 84, 206, 74, 30, "确认");
    add_click(btn, events_confirm_cb, NULL);
    btn = button(r, 162, 206, 74, 30, "返回");
    add_click(btn, events_back_cb, NULL);
    btn = button(r, 240, 206, 74, 30, "下一页");
    add_click(btn, events_page_cb, (void *)(intptr_t)1);

    events_refresh();
}

static const char *time_weekday_text(int wday){static const char*days[]={"周日","周一","周二","周三","周四","周五","周六"};return (wday>=0&&wday<=6)?days[wday]:days[0];}
static uint8_t time_days_in_month(uint16_t y,uint8_t m){static const uint8_t d[]={31,28,31,30,31,30,31,31,30,31,30,31};if(m==2&&((y%4==0&&y%100!=0)||(y%400==0)))return 29;if(m<1||m>12)return 31;return d[m-1];}
static void time_clamp_day(void){uint8_t max=time_days_in_month(time_year,time_mon);if(time_day>max)time_day=max;if(time_day<1)time_day=1;}
static int time_wday(void){struct tm tmv={0};tmv.tm_year=(int)time_year-1900;tmv.tm_mon=(int)time_mon-1;tmv.tm_mday=(int)time_day;tmv.tm_isdst=-1;if(mktime(&tmv)<0)return 0;return tmv.tm_wday;}
static bool time_alive(void){return time_root&&lv_obj_is_valid(time_root);}
static void time_set_page(uint8_t p){time_page=p?1:0;if(!time_alive())return;for(uint8_t i=0;i<2;i++){if(time_page_box[i]){if(i==time_page)lv_obj_remove_flag(time_page_box[i],LV_OBJ_FLAG_HIDDEN);else lv_obj_add_flag(time_page_box[i],LV_OBJ_FLAG_HIDDEN);}}if(time_arrow_l){if(time_page==1)lv_obj_remove_flag(time_arrow_l,LV_OBJ_FLAG_HIDDEN);else lv_obj_add_flag(time_arrow_l,LV_OBJ_FLAG_HIDDEN);}if(time_arrow_r){if(time_page==0)lv_obj_remove_flag(time_arrow_r,LV_OBJ_FLAG_HIDDEN);else lv_obj_add_flag(time_arrow_r,LV_OBJ_FLAG_HIDDEN);}}
static void time_refresh(void){char b[48];time_clamp_day();if(time_label_obj){if(time_use_24h){snprintf(b,sizeof(b),"24H %02u:%02u:%02u",time_h,time_m,time_s);}else{uint8_t h=(uint8_t)(time_h%12);if(h==0)h=12;snprintf(b,sizeof(b),"%s %02u:%02u:%02u",time_h<12?"AM":"PM",h,time_m,time_s);}lv_label_set_text(time_label_obj,b);}if(time_date_label){snprintf(b,sizeof(b),"%04u-%02u-%02u",time_year,time_mon,time_day);lv_label_set_text(time_date_label,b);}if(time_weekday_label)lv_label_set_text(time_weekday_label,time_weekday_text(time_wday()));}
static void time_adj_cb(lv_event_t*e){if(lv_event_get_code(e)!=LV_EVENT_CLICKED)return;int d=(int)(intptr_t)lv_event_get_user_data(e);if(d==1){if(time_use_24h)time_h=(uint8_t)((time_h+1)%24);else{bool pm=time_h>=12;uint8_t h=(uint8_t)((time_h%12+1)%12);time_h=(uint8_t)(h+(pm?12:0));}}else if(d==-1){if(time_use_24h)time_h=(uint8_t)((time_h+23)%24);else{bool pm=time_h>=12;uint8_t h=(uint8_t)((time_h%12+11)%12);time_h=(uint8_t)(h+(pm?12:0));}}else if(d==2)time_m=(uint8_t)((time_m+1)%60);else if(d==-2)time_m=(uint8_t)((time_m+59)%60);else if(d==3)time_s=(uint8_t)((time_s+1)%60);else if(d==-3)time_s=(uint8_t)((time_s+59)%60);else if(d==10)time_year=(uint16_t)(time_year<2099?time_year+1:2000);else if(d==-10)time_year=(uint16_t)(time_year>2000?time_year-1:2099);else if(d==20)time_mon=(uint8_t)(time_mon<12?time_mon+1:1);else if(d==-20)time_mon=(uint8_t)(time_mon>1?time_mon-1:12);else if(d==30){time_day++;if(time_day>time_days_in_month(time_year,time_mon))time_day=1;}else if(d==-30){if(time_day>1)time_day--;else time_day=time_days_in_month(time_year,time_mon);}else if(d==100)time_use_24h=true;else if(d==101){time_use_24h=false;if(time_h>=12)time_h=(uint8_t)(time_h-12);}else if(d==102){time_use_24h=false;if(time_h<12)time_h=(uint8_t)(time_h+12);}time_refresh();}
static void time_save_cb(lv_event_t*e){if(lv_event_get_code(e)!=LV_EVENT_CLICKED)return;struct tm tmv={0};struct timeval now={0};tmv.tm_year=(int)time_year-1900;tmv.tm_mon=(int)time_mon-1;tmv.tm_mday=(int)time_day;tmv.tm_hour=time_h;tmv.tm_min=time_m;tmv.tm_sec=time_s;tmv.tm_isdst=-1;setenv("TZ","CST-8",1);tzset();time_t epoch=mktime(&tmv);if(epoch<0){if(time_status_label)lv_label_set_text(time_status_label,"Invalid");return;}localtime_r(&epoch,&tmv);now.tv_sec=epoch;now.tv_usec=0;if(settimeofday(&now,NULL)!=0){if(time_status_label)lv_label_set_text(time_status_label,"Failed");return;}rtc_ds3231_set_time(&tmv);ui_clock_data_t data;ui_clock_get_data(&data);data.sync_from_system_time=true;data.hour=(uint8_t)tmv.tm_hour;data.minute=(uint8_t)tmv.tm_min;data.second=(uint8_t)tmv.tm_sec;data.use_24h=time_use_24h;strftime(data.date_text,sizeof(data.date_text),"%Y-%m-%d",&tmv);snprintf(data.weekday,sizeof(data.weekday),"%s",time_weekday_text(tmv.tm_wday));ui_clock_set_data_silent(&data);if(time_status_label)lv_label_set_text(time_status_label,"Saved");lv_async_call(clock_async,NULL);}
static void time_pointer(lv_event_t*e){lv_event_code_t c=lv_event_get_code(e);lv_indev_t*i=lv_indev_active();if(!i||!time_alive())return;if(c==LV_EVENT_PRESSED){lv_indev_get_point(i,&time_press);time_last=time_press;time_pressed=true;}else if(c==LV_EVENT_PRESSING&&time_pressed){lv_indev_get_point(i,&time_last);}else if(c==LV_EVENT_RELEASED&&time_pressed){lv_point_t p;lv_indev_get_point(i,&p);if(p.x==time_press.x&&p.y==time_press.y)p=time_last;int dx=p.x-time_press.x,dy=p.y-time_press.y;if(dy<0)dy=-dy;time_pressed=false;if(dy>SWIPE_Y)return;if(dx<-SWIPE_X&&time_page==0)time_set_page(1);else if(dx>SWIPE_X&&time_page==1)time_set_page(0);}}
static void time_bind_tree(lv_obj_t*o){lv_obj_add_flag(o,LV_OBJ_FLAG_CLICKABLE);lv_obj_add_event_cb(o,time_pointer,LV_EVENT_PRESSED,NULL);lv_obj_add_event_cb(o,time_pointer,LV_EVENT_PRESSING,NULL);lv_obj_add_event_cb(o,time_pointer,LV_EVENT_RELEASED,NULL);uint32_t n=lv_obj_get_child_count(o);for(uint32_t i=0;i<n;i++)time_bind_tree(lv_obj_get_child(o,i));}
static void time_add_btn(lv_obj_t*p,int x,int y,int w,const char*t,int id){lv_obj_t*b=button(p,x,y,w,30,t);add_click(b,time_adj_cb,(void*)(intptr_t)id);}
static void time_settings_create(void){lv_obj_t*scr=lv_screen_active();lv_obj_clean(scr);memset(time_page_box,0,sizeof(time_page_box));time_root=NULL;time_label_obj=NULL;time_date_label=NULL;time_weekday_label=NULL;time_status_label=NULL;time_arrow_l=NULL;time_arrow_r=NULL;time_pressed=false;time_t now=time(NULL);struct tm tmv={0};ui_clock_data_t d;ui_clock_get_data(&d);if(now>0)localtime_r(&now,&tmv);if(tmv.tm_year+1900<2024){unsigned y=2026,m=1,day=1;sscanf(d.date_text,"%u-%u-%u",&y,&m,&day);tmv.tm_year=(int)y-1900;tmv.tm_mon=(int)m-1;tmv.tm_mday=(int)day;tmv.tm_hour=d.hour;tmv.tm_min=d.minute;tmv.tm_sec=d.second;}time_year=(uint16_t)(tmv.tm_year+1900);time_mon=(uint8_t)(tmv.tm_mon+1);time_day=(uint8_t)tmv.tm_mday;time_h=(uint8_t)tmv.tm_hour;time_m=(uint8_t)tmv.tm_min;time_s=(uint8_t)tmv.tm_sec;time_use_24h=d.use_24h;time_clamp_day();lv_obj_t*r=obj(scr,0,0,W,H);time_root=r;lv_obj_set_style_bg_color(r,BG,0);lv_obj_set_style_bg_opa(r,LV_OPA_COVER,0);lv_obj_t*t=label(r,"设置时间",&font_cn_24,WHITE);lv_obj_align(t,LV_ALIGN_TOP_MID,0,8);page_back(r,settings_back);time_arrow_l=label(r,"<",&font_cn_24,DIM);lv_obj_set_pos(time_arrow_l,4,104);lv_obj_set_width(time_arrow_l,28);time_arrow_r=label(r,">",&font_cn_24,DIM);lv_obj_set_pos(time_arrow_r,288,104);lv_obj_set_width(time_arrow_r,28);time_status_label=label(r,"",LV_FONT_DEFAULT,DIM);lv_obj_set_pos(time_status_label,106,214);lv_obj_set_width(time_status_label,108);lv_obj_t*p0=obj(r,0,38,320,202);time_page_box[0]=p0;lv_obj_set_style_bg_color(p0,BG,0);lv_obj_set_style_bg_opa(p0,LV_OPA_COVER,0);time_label_obj=label(p0,"",&font_cn_24,ACCENT);lv_obj_set_pos(time_label_obj,0,10);time_add_btn(p0,34,62,62,"H+",1);time_add_btn(p0,129,62,62,"M+",2);time_add_btn(p0,224,62,62,"S+",3);time_add_btn(p0,34,96,62,"H-",-1);time_add_btn(p0,129,96,62,"M-",-2);time_add_btn(p0,224,96,62,"S-",-3);time_add_btn(p0,34,132,62,"24H",100);time_add_btn(p0,129,132,62,"AM",101);time_add_btn(p0,224,132,62,"PM",102);lv_obj_t*save0=button(p0,70,166,80,30,"保存");add_click(save0,time_save_cb,NULL);lv_obj_t*back0=button(p0,174,166,80,30,"返回");add_click(back0,settings_back,NULL);lv_obj_t*p1=obj(r,0,38,320,202);time_page_box[1]=p1;lv_obj_set_style_bg_color(p1,BG,0);lv_obj_set_style_bg_opa(p1,LV_OPA_COVER,0);time_date_label=label(p1,"",&font_cn_24,ACCENT);lv_obj_set_pos(time_date_label,0,6);time_weekday_label=label(p1,"",&font_cn_24,WHITE);lv_obj_set_pos(time_weekday_label,0,42);time_add_btn(p1,34,84,62,"Y+",10);time_add_btn(p1,129,84,62,"M+",20);time_add_btn(p1,224,84,62,"D+",30);time_add_btn(p1,34,128,62,"Y-",-10);time_add_btn(p1,129,128,62,"M-",-20);time_add_btn(p1,224,128,62,"D-",-30);lv_obj_t*save1=button(p1,70,168,80,30,"保存");add_click(save1,time_save_cb,NULL);lv_obj_t*back1=button(p1,174,168,80,30,"返回");add_click(back1,settings_back,NULL);time_bind_tree(p0);time_bind_tree(p1);time_set_page(0);time_refresh();}static void time_entry_cb(lv_event_t*e){if(lv_event_get_code(e)==LV_EVENT_CLICKED)lv_async_call(time_settings_create_async,NULL);}
static void change_pin_create(void);
static void change_pin_create_async(void *ud){(void)ud;change_pin_create();}
static void change_pin_entry_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        lv_async_call(change_pin_create_async, NULL);
    }
}

static lv_obj_t *vol_value_label;
static uint8_t vol_ui_value;

static void volume_refresh_label(void)
{
    char b[32];
    if (vol_value_label == NULL || !lv_obj_is_valid(vol_value_label)) {
        return;
    }
    snprintf(b, sizeof(b), "%u / 30", (unsigned)vol_ui_value);
    lv_label_set_text(vol_value_label, b);
}

static void volume_apply(void)
{
    esp_err_t ret = dfplayer_set_volume(vol_ui_value);
    if (ret != ESP_OK) {
        ESP_LOGW("UI_MENU", "set volume failed: %s", esp_err_to_name(ret));
    }
    volume_refresh_label();
}

static void volume_adj_cb(lv_event_t *e)
{
    int delta;
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) {
        return;
    }
    delta = (int)(intptr_t)lv_event_get_user_data(e);
    if (delta > 0) {
        if (vol_ui_value < 30) {
            vol_ui_value++;
        }
    } else if (delta < 0) {
        if (vol_ui_value > 0) {
            vol_ui_value--;
        }
    }
    volume_apply();
}

static void volume_settings_create(void)
{
    lv_obj_t *scr = lv_screen_active();
    lv_obj_t *r;
    lv_obj_t *t;
    lv_obj_t *minus;
    lv_obj_t *plus;
    lv_obj_t *hint;

    lv_obj_clean(scr);
    vol_ui_value = dfplayer_get_volume();
    if (vol_ui_value > 30) {
        vol_ui_value = 30;
    }

    r = obj(scr, 0, 0, W, H);
    lv_obj_set_style_bg_color(r, BG, 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
    t = label(r, "音量设置", &font_cn_24, WHITE);
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 8);
    page_back(r, wifi_back_cb); /* back to settings */

    minus = button(r, 40, 90, 64, 48, "-");
    add_click(minus, volume_adj_cb, (void *)(intptr_t)-1);
    vol_value_label = label(r, "0 / 30", &font_cn_24, ACCENT);
    lv_obj_set_pos(vol_value_label, 110, 100);
    lv_obj_set_width(vol_value_label, 100);
    plus = button(r, 216, 90, 64, 48, "+");
    add_click(plus, volume_adj_cb, (void *)(intptr_t)1);
    hint = label(r, "范围 0-30", &font_cn_24, DIM);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -24);
    volume_refresh_label();
}

static void volume_settings_create_async(void *ud)
{
    (void)ud;
    volume_settings_create();
}

static void volume_entry_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        lv_async_call(volume_settings_create_async, NULL);
    }
}

static void settings_create(void)
{
    lv_obj_t *scr = lv_screen_active();
    lv_obj_clean(scr);
    lv_obj_t *r = obj(scr, 0, 0, W, H);
    lv_obj_set_style_bg_color(r, BG, 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
    lv_obj_t *t = label(r, "\xE8\xAE\xBE\xE7\xBD\xAE", &font_cn_24, WHITE); /* 设置 */
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 8);
    page_back(r, settings_back);
    lv_obj_t *time = button(r, 60, 40, 200, 36, "\xE8\xAE\xBE\xE7\xBD\xAE\xE6\x97\xB6\xE9\x97\xB4"); /* 设置时间 */
    add_click(time, time_entry_cb, NULL);
    lv_obj_t *w = button(r, 60, 84, 200, 36, "WiFi\xE8\xAE\xBE\xE7\xBD\xAE"); /* WiFi设置 */
    add_click(w, wifi_entry, NULL);
    lv_obj_t *vol = button(r, 60, 128, 200, 36, "音量设置");
    add_click(vol, volume_entry_cb, NULL);
    lv_obj_t *pin = button(r, 60, 172, 200, 36, "\xE4\xBF\xAE\xE6\x94\xB9\xE5\xAF\x86\xE7\xA0\x81"); /* 修改密码 */
    add_click(pin, change_pin_entry_cb, NULL);
}
#if 0 /* sealed: assistant page archived — phone-side ASR instead */
typedef struct {
    lv_obj_t *root;
    lv_obj_t *status_label;
    lv_obj_t *result_label;
    volatile bool busy;
    esp_err_t last_error;
    app_voice_status_t last_voice;
} assistant_ui_t;

static assistant_ui_t assistant_ui;

static bool assistant_alive(void)
{
    return assistant_ui.root != NULL && lv_obj_is_valid(assistant_ui.root);
}

static void assistant_start_done(void *user_data)
{
    (void)user_data;
    if (!assistant_alive()) {
        return;
    }

    assistant_ui.busy = false;
    if (assistant_ui.last_error != ESP_OK) {
        lv_label_set_text(assistant_ui.status_label, "启动失败");
        lv_label_set_text(assistant_ui.result_label, esp_err_to_name(assistant_ui.last_error));
        return;
    }

    if (assistant_ui.last_voice.last_cmd_id > 0) {
        lv_label_set_text(assistant_ui.status_label, "已识别");
        lv_label_set_text(assistant_ui.result_label,
                          assistant_ui.last_voice.last_text[0]
                              ? assistant_ui.last_voice.last_text
                              : "命令已执行");
    } else {
        lv_label_set_text(assistant_ui.status_label, "未识别");
        lv_label_set_text(assistant_ui.result_label, "超时，请再说一次");
    }
}

static void assistant_start_task(void *arg)
{
    (void)arg;
    app_voice_status_t before;
    app_voice_get_status(&before);
    uint32_t cmd_before = before.cmd_count;

    esp_err_t ret = app_voice_begin_listening();
    assistant_ui.last_error = ret;
    if (ret != ESP_OK) {
        memset(&assistant_ui.last_voice, 0, sizeof(assistant_ui.last_voice));
        lv_async_call(assistant_start_done, NULL);
        vTaskDelete(NULL);
        return;
    }

    /* Wait until MultiNet finishes this listen window (detect or timeout). */
    for (int i = 0; i < 80; i++) {
        vTaskDelay(pdMS_TO_TICKS(100));
        app_voice_status_t st;
        app_voice_get_status(&st);
        if (!st.listening) {
            assistant_ui.last_voice = st;
            if (st.cmd_count == cmd_before) {
                assistant_ui.last_voice.last_cmd_id = 0;
                assistant_ui.last_voice.last_text[0] = '\0';
            }
            lv_async_call(assistant_start_done, NULL);
            vTaskDelete(NULL);
            return;
        }
    }

    app_voice_get_status(&assistant_ui.last_voice);
    assistant_ui.last_voice.last_cmd_id = 0;
    assistant_ui.last_voice.last_text[0] = '\0';
    assistant_ui.last_error = ESP_OK;
    lv_async_call(assistant_start_done, NULL);
    vTaskDelete(NULL);
}

static void assistant_start_cb(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || assistant_ui.busy) {
        return;
    }

    assistant_ui.busy = true;
    lv_label_set_text(assistant_ui.status_label, "请说话...");
    lv_label_set_text(assistant_ui.result_label, "正在听固定命令");
    if (xTaskCreate(assistant_start_task, "asst_listen", 4096, NULL,
                    tskIDLE_PRIORITY + 1, NULL) != pdPASS) {
        assistant_ui.busy = false;
        lv_label_set_text(assistant_ui.status_label, "创建任务失败");
    }
}

static void assistant_delete_cb(lv_event_t *event)
{
    (void)event;
    assistant_ui.root = NULL;
}

static void assistant_create(void)
{
    lv_obj_t *scr = lv_screen_active();
    lv_obj_clean(scr);
    memset(&assistant_ui, 0, sizeof(assistant_ui));

    lv_obj_t *r = obj(scr, 0, 0, W, H);
    assistant_ui.root = r;
    lv_obj_add_event_cb(r, assistant_delete_cb, LV_EVENT_DELETE, NULL);
    lv_obj_set_style_bg_color(r, BG, 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);

    lv_obj_t *title = label(r, "助手", &font_cn_24, WHITE);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 8);
    page_back(r, stub_back);

    lv_obj_t *hint = label(r, "离线语音：闹钟命令", &font_cn_24, DIM);
    lv_obj_set_pos(hint, 0, 48);

    lv_obj_t *start = button(r, 60, 90, 200, 50, "开始听");
    add_click(start, assistant_start_cb, NULL);

    assistant_ui.status_label = label(r, "点击开始听", &font_cn_24, ACCENT);
    lv_obj_set_pos(assistant_ui.status_label, 0, 156);
    assistant_ui.result_label = label(r, "例如：关闭闹钟 / 八点半", &font_cn_24, DIM);
    lv_obj_set_pos(assistant_ui.result_label, 8, 196);
    lv_obj_set_width(assistant_ui.result_label, 304);
}

static void assistant_create_async(void *user_data){(void)user_data;assistant_create();}
static void assistant_entry_cb(lv_event_t*e){if(lv_event_get_code(e)==LV_EVENT_CLICKED)lv_async_call(assistant_create_async,NULL);}
#endif /* sealed assistant */
static void settings_cb(lv_event_t*e){if(lv_event_get_code(e)==LV_EVENT_CLICKED)lv_async_call(settings_create_async,NULL);}static void weather_cb(lv_event_t*e){if(lv_event_get_code(e)==LV_EVENT_CLICKED)lv_async_call(weather_create_async,NULL);}static void alarm_cb(lv_event_t*e){if(lv_event_get_code(e)==LV_EVENT_CLICKED)lv_async_call(alarm_create_async,NULL);}static void events_cb(lv_event_t*e){if(lv_event_get_code(e)==LV_EVENT_CLICKED)lv_async_call(events_create_async,NULL);}static void placeholder_cb(lv_event_t*e){if(lv_event_get_code(e)!=LV_EVENT_CLICKED)return;lv_obj_t*scr=lv_screen_active();lv_obj_clean(scr);lv_obj_t*r=obj(scr,0,0,W,H);lv_obj_set_style_bg_color(r,BG,0);lv_obj_set_style_bg_opa(r,LV_OPA_COVER,0);lv_obj_t*t=label(r,(const char*)lv_event_get_user_data(e),&font_cn_24,WHITE);lv_obj_align(t,LV_ALIGN_TOP_MID,0,8);lv_obj_t*l=label(r,"暂无消息",&font_cn_24,DIM);lv_obj_set_pos(l,0,102);page_back(r,stub_back);}

/* ---- PIN unlock screen ---- */
static lv_obj_t *lock_pin_ta;
static lv_obj_t *lock_status_label;

static void lock_set_status(const char *text)
{
    if (lock_status_label) {
        lv_label_set_text(lock_status_label, text ? text : "");
    }
}

static void lock_key_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED || lock_pin_ta == NULL) {
        return;
    }

    const char *k = (const char *)lv_event_get_user_data(e);
    if (k == NULL) {
        return;
    }

    if (strcmp(k, "<") == 0) {
        lv_textarea_delete_char(lock_pin_ta);
        return;
    }
    if (strcmp(k, "CLR") == 0) {
        lv_textarea_set_text(lock_pin_ta, "");
        return;
    }
    if (strcmp(k, "OK") == 0) {
        const char *pin = lv_textarea_get_text(lock_pin_ta);
        esp_err_t ret = app_security_try_unlock(pin ? pin : "");
        if (ret == ESP_OK) {
            lock_set_status("\xE8\xA7\xA3\xE9\x94\x81\xE6\x88\x90\xE5\x8A\x9F"); /* 解锁成功 */
            lv_async_call(clock_async, NULL);
            return;
        }
        if (ret == ESP_ERR_INVALID_STATE) {
            /* 请靠近磁铁 */
            lock_set_status("\xE8\xAF\xB7\xE9\x9D\xA0\xE8\xBF\x91\xE7\xA3\x81\xE9\x93\x81");
        } else {
            /* 密码错误 */
            lock_set_status("\xE5\xAF\x86\xE7\xA0\x81\xE9\x94\x99\xE8\xAF\xAF");
        }
        lv_textarea_set_text(lock_pin_ta, "");
        return;
    }

    lv_textarea_add_text(lock_pin_ta, k);
}

static lv_obj_t *lock_key_button(lv_obj_t *p, int x, int y, int w, const char *t)
{
    lv_obj_t *b = obj(p, x, y, w, 28);
    lv_obj_set_style_bg_color(b, PANEL, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_border_color(b, DIM, 0);
    lv_obj_set_style_radius(b, 4, 0);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *l = label(b, t, LV_FONT_DEFAULT, WHITE);
    lv_obj_center(l);
    lv_obj_add_flag(l, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(l, LV_OBJ_FLAG_EVENT_BUBBLE);
    add_click(b, lock_key_cb, (void *)t);
    return b;
}

void ui_lock_create(void)
{
    static const char *const nums[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"};
    lv_obj_t *scr = lv_screen_active();
    lv_obj_clean(scr);

    lock_pin_ta = NULL;
    lock_status_label = NULL;

    lv_obj_t *r = obj(scr, 0, 0, W, H);
    lv_obj_set_style_bg_color(r, BG, 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);

    /* 解锁 */
    lv_obj_t *t = label(r, "\xE8\xA7\xA3\xE9\x94\x81", &font_cn_24, WHITE);
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 8);
    page_back(r, menu_back);

    lock_pin_ta = lv_textarea_create(r);
    lv_obj_set_pos(lock_pin_ta, 40, 48);
    lv_obj_set_size(lock_pin_ta, 240, 36);
    lv_textarea_set_one_line(lock_pin_ta, true);
    lv_textarea_set_password_mode(lock_pin_ta, true);
    lv_textarea_set_max_length(lock_pin_ta, APP_SECURITY_PIN_MAX_LEN);
    lv_textarea_set_placeholder_text(lock_pin_ta, "PIN");
    lv_obj_set_style_bg_color(lock_pin_ta, PANEL, 0);
    lv_obj_set_style_bg_opa(lock_pin_ta, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(lock_pin_ta, 1, 0);
    lv_obj_set_style_border_color(lock_pin_ta, WHITE, 0);
    lv_obj_set_style_text_color(lock_pin_ta, WHITE, 0);
    lv_obj_set_style_text_font(lock_pin_ta, &font_cn_24, 0);

    lock_status_label = label(r, "", &font_cn_24, ACCENT);
    lv_obj_set_pos(lock_status_label, 0, 92);
    lv_obj_set_width(lock_status_label, 320);

    lv_obj_t *kb = obj(r, 0, 128, 320, 112);
    lv_obj_set_style_bg_color(kb, BG, 0);
    lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, 0);

    for (uint8_t i = 0; i < 10; i++) {
        lock_key_button(kb, 8 + (int)i * 31, 4, 28, nums[i]);
    }
    lock_key_button(kb, 40, 40, 70, "<");
    lock_key_button(kb, 125, 40, 70, "CLR");
    lock_key_button(kb, 210, 40, 70, "OK");
}

/* ---- Change PIN (settings) ---- */
static lv_obj_t *cpin_ta;
static lv_obj_t *cpin_status_label;
static lv_obj_t *cpin_hint_label;
static uint8_t cpin_step; /* 0=old, 1=new */
static char cpin_old[APP_SECURITY_PIN_MAX_LEN + 1];

static void cpin_set_status(const char *text)
{
    if (cpin_status_label) {
        lv_label_set_text(cpin_status_label, text ? text : "");
    }
}

static void cpin_set_hint(void)
{
    if (cpin_hint_label == NULL) {
        return;
    }
    if (cpin_step == 0) {
        /* 请输入原密码 */
        lv_label_set_text(cpin_hint_label,
                          "\xE8\xAF\xB7\xE8\xBE\x93\xE5\x85\xA5\xE5\x8E\x9F\xE5\xAF\x86\xE7\xA0\x81");
    } else {
        /* 请输入新密码 */
        lv_label_set_text(cpin_hint_label,
                          "\xE8\xAF\xB7\xE8\xBE\x93\xE5\x85\xA5\xE6\x96\xB0\xE5\xAF\x86\xE7\xA0\x81");
    }
}

static void cpin_back_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        memset(cpin_old, 0, sizeof(cpin_old));
        lv_async_call(settings_create_async, NULL);
    }
}

static void cpin_key_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED || cpin_ta == NULL) {
        return;
    }

    const char *k = (const char *)lv_event_get_user_data(e);
    if (k == NULL) {
        return;
    }

    if (strcmp(k, "<") == 0) {
        lv_textarea_delete_char(cpin_ta);
        return;
    }
    if (strcmp(k, "CLR") == 0) {
        lv_textarea_set_text(cpin_ta, "");
        return;
    }
    if (strcmp(k, "OK") == 0) {
        const char *pin = lv_textarea_get_text(cpin_ta);
        if (pin == NULL) {
            pin = "";
        }

        if (cpin_step == 0) {
            if (app_security_verify_pin(pin) != ESP_OK) {
                cpin_set_status("\xE5\xAF\x86\xE7\xA0\x81\xE9\x94\x99\xE8\xAF\xAF"); /* 密码错误 */
                lv_textarea_set_text(cpin_ta, "");
                return;
            }
            snprintf(cpin_old, sizeof(cpin_old), "%s", pin);
            cpin_step = 1;
            lv_textarea_set_text(cpin_ta, "");
            cpin_set_hint();
            cpin_set_status("");
            return;
        }

        esp_err_t ret = app_security_change_pin(cpin_old, pin);
        memset(cpin_old, 0, sizeof(cpin_old));
        if (ret == ESP_OK) {
            cpin_set_status("\xE4\xBF\xAE\xE6\x94\xB9\xE6\x88\x90\xE5\x8A\x9F"); /* 修改成功 */
            lv_async_call(settings_create_async, NULL);
            return;
        }
        if (ret == ESP_ERR_INVALID_SIZE) {
            /* 至少4位 */
            cpin_set_status("\xE8\x87\xB3\xE5\xB0\x91""4""\xE4\xBD\x8D"); /* 至少4位 */
        } else {
            cpin_set_status("\xE4\xBF\xAE\xE6\x94\xB9\xE5\xA4\xB1\xE8\xB4\xA5"); /* 修改失败 */
        }
        lv_textarea_set_text(cpin_ta, "");
        return;
    }

    lv_textarea_add_text(cpin_ta, k);
}

static lv_obj_t *cpin_key_button(lv_obj_t *p, int x, int y, int w, const char *t)
{
    lv_obj_t *b = obj(p, x, y, w, 28);
    lv_obj_set_style_bg_color(b, PANEL, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_border_color(b, DIM, 0);
    lv_obj_set_style_radius(b, 4, 0);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *l = label(b, t, LV_FONT_DEFAULT, WHITE);
    lv_obj_center(l);
    lv_obj_add_flag(l, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(l, LV_OBJ_FLAG_EVENT_BUBBLE);
    add_click(b, cpin_key_cb, (void *)t);
    return b;
}

static void change_pin_create(void)
{
    static const char *const nums[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"};
    lv_obj_t *scr = lv_screen_active();
    lv_obj_clean(scr);

    cpin_ta = NULL;
    cpin_status_label = NULL;
    cpin_hint_label = NULL;
    cpin_step = 0;
    memset(cpin_old, 0, sizeof(cpin_old));

    lv_obj_t *r = obj(scr, 0, 0, W, H);
    lv_obj_set_style_bg_color(r, BG, 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);

    /* 修改密码 */
    lv_obj_t *t = label(r, "\xE4\xBF\xAE\xE6\x94\xB9\xE5\xAF\x86\xE7\xA0\x81", &font_cn_24, WHITE);
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 8);
    page_back(r, cpin_back_cb);

    cpin_hint_label = label(r, "", &font_cn_24, DIM);
    lv_obj_set_pos(cpin_hint_label, 0, 40);
    lv_obj_set_width(cpin_hint_label, 320);
    cpin_set_hint();

    cpin_ta = lv_textarea_create(r);
    lv_obj_set_pos(cpin_ta, 40, 72);
    lv_obj_set_size(cpin_ta, 240, 36);
    lv_textarea_set_one_line(cpin_ta, true);
    lv_textarea_set_password_mode(cpin_ta, true);
    lv_textarea_set_max_length(cpin_ta, APP_SECURITY_PIN_MAX_LEN);
    lv_textarea_set_placeholder_text(cpin_ta, "PIN");
    lv_obj_set_style_bg_color(cpin_ta, PANEL, 0);
    lv_obj_set_style_bg_opa(cpin_ta, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(cpin_ta, 1, 0);
    lv_obj_set_style_border_color(cpin_ta, WHITE, 0);
    lv_obj_set_style_text_color(cpin_ta, WHITE, 0);
    lv_obj_set_style_text_font(cpin_ta, &font_cn_24, 0);

    cpin_status_label = label(r, "", &font_cn_24, ACCENT);
    lv_obj_set_pos(cpin_status_label, 0, 112);
    lv_obj_set_width(cpin_status_label, 320);

    lv_obj_t *kb = obj(r, 0, 148, 320, 92);
    lv_obj_set_style_bg_color(kb, BG, 0);
    lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, 0);

    for (uint8_t i = 0; i < 10; i++) {
        cpin_key_button(kb, 8 + (int)i * 31, 4, 28, nums[i]);
    }
    cpin_key_button(kb, 40, 40, 70, "<");
    cpin_key_button(kb, 125, 40, 70, "CLR");
    cpin_key_button(kb, 210, 40, 70, "OK");
}

void ui_menu_create(void)
{
    lv_obj_t *scr = lv_screen_active();
    lv_obj_clean(scr);
    lv_obj_t *r = obj(scr, 0, 0, W, H);
    lv_obj_set_style_bg_color(r, BG, 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
    lv_obj_t *b = button(r, 284, 4, 32, 32, "");
    add_click(b, menu_back, NULL);
    back_icon(b);
    lv_obj_t *t = label(r, "菜单", &font_cn_24, WHITE);
    lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 8);
    lv_obj_t *sbtn = button(r, 24, 48, 128, 36, "设置");
    add_click(sbtn, settings_cb, NULL);
    lv_obj_t *we = button(r, 168, 48, 128, 36, "天气");
    add_click(we, weather_cb, NULL);
    lv_obj_t *a = button(r, 24, 98, 128, 36, "闹钟");
    add_click(a, alarm_cb, NULL);
    lv_obj_t *ev = button(r, 168, 98, 128, 36, "事件");
    add_click(ev, events_cb, NULL);
    lv_obj_t *sm = button(r, 24, 148, 128, 36, "烟雾");
    add_click(sm, smoke_entry_cb, NULL);
    /* 助手页已封存：语音识别改由手机端完成 */
}

static void ui_page_open_remote_async(void *user_data)
{
    const char *page = (const char *)user_data;
    ui_clock_leave_for_page();
    if (page == NULL) {
        return;
    }
    if (strcmp(page, "weather") == 0) {
        weather_create();
    } else if (strcmp(page, "smoke") == 0) {
        smoke_create();
    } else if (strcmp(page, "events") == 0) {
        events_create();
    } else if (strcmp(page, "home") == 0) {
        ui_navigate_to_clock();
    }
}

static esp_err_t ui_page_open_remote(const char *page)
{
    if (!app_security_is_unlocked()) {
        return ESP_ERR_INVALID_STATE;
    }
    if (page == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    lv_async_call(ui_page_open_remote_async, (void *)page);
    return ESP_OK;
}

esp_err_t ui_weather_open_remote(void)
{
    return ui_page_open_remote("weather");
}

esp_err_t ui_smoke_open_remote(void)
{
    return ui_page_open_remote("smoke");
}

esp_err_t ui_events_open_remote(void)
{
    return ui_page_open_remote("events");
}

esp_err_t ui_home_open_remote(void)
{
    return ui_page_open_remote("home");
}

static void ui_events_refresh_if_open_async(void *user_data)
{
    (void)user_data;
    if (!events_alive()) {
        return;
    }
    evui.count = ui_events_get_upcoming(evui.items, UI_EVENTS_MAX_COUNT);
    if (evui.detail_mode) {
        evui.detail_mode = false;
        events_set_list_visible(true);
    }
    evui.selected = -1;
    events_refresh();
}

void ui_events_refresh_if_open(void)
{
    lv_async_call(ui_events_refresh_if_open_async, NULL);
}







