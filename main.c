#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "socket.h"
#include "lvgl.h"
#include "FreeRTOS.h"
#include "task.h"

static const char *channels[5] = { "HDMI", "AV", "YPBPR", "USB-1", "USB-2" };
#define NCH 5
/* 2s 提示页使用的大号字体（TinyTTF 从系统字体动态加载） */
#define POPUP_FONT_SIZE 32
static lv_font_t *g_popup_font = NULL;
static uint8_t *g_ttf_buf = NULL;
static size_t g_ttf_len = 0;
//默认用HDMI
static int g_cursor = 0;
static int g_current = 0;

//LVGL 界面对象//
static lv_obj_t *g_row[NCH];
static lv_obj_t *g_cur_label;

//切换成功提示页//
static lv_obj_t *g_main_scr;
static lv_obj_t *g_popup_scr;
static lv_obj_t *g_popup_label;
static lv_timer_t *g_popup_timer = NULL;

/* 提示页显示 2s 后自动切回主界面 */
static void popup_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    g_popup_timer = NULL;
    lv_screen_load(g_main_scr);
}

/* 读取系统黑体并生成大号字体，失败时返回 NULL（调用方回退到内置 16px 字体） */
static void init_popup_font(void)
{
    const char *paths[] = {
        "C:/Windows/Fonts/simhei.ttf",
        "C:/Windows/Fonts/msyh.ttc",
        NULL
    };

    for (int i = 0; paths[i] != NULL && g_ttf_buf == NULL; ++i) {
        FILE *fp = fopen(paths[i], "rb");
        if (fp == NULL)
            continue;
        fseek(fp, 0, SEEK_END);
        long len = ftell(fp);
        fseek(fp, 0, SEEK_SET);
        if (len > 0) {
            uint8_t *buf = malloc((size_t)len);
            if (buf != NULL && fread(buf, 1, (size_t)len, fp) == (size_t)len) {
                g_ttf_buf = buf;
                g_ttf_len = (size_t)len;
            } else {
                free(buf);
            }
        }
        fclose(fp);
    }

    if (g_ttf_buf != NULL) {
        g_popup_font = lv_tiny_ttf_create_data(g_ttf_buf, g_ttf_len, POPUP_FONT_SIZE);
        if (g_popup_font == NULL)
            printf("popup font create failed\n");
    } else {
        printf("popup font file not found\n");
    }
}

/*
* name :craete_ui(void)
* Func : LVGL 主界面创建
* parm : void
* retval: void
*/
static void create_ui(void)
{
    lv_obj_t *scr = lv_screen_active();
    g_main_scr = scr;

    init_popup_font();

    for (int i = 0; i < NCH; ++i) {
        g_row[i] = lv_label_create(scr);
        lv_obj_set_style_text_font(g_row[i], &lv_font_source_han_sans_sc_16_cjk, 0);
        lv_obj_set_size(g_row[i], 280, 28);
        lv_obj_set_style_pad_left(g_row[i], 10, 0);
        lv_obj_set_style_pad_top(g_row[i], 5, 0);
        lv_obj_set_pos(g_row[i], 20, 20 + i * 34);
    }
    g_cur_label = lv_label_create(scr);
    lv_obj_set_style_text_font(g_cur_label, &lv_font_source_han_sans_sc_16_cjk, 0);
    lv_obj_set_pos(g_cur_label, 20, 20 + NCH * 34 + 10);

    /* 切换成功的独立提示页 */
    g_popup_scr = lv_obj_create(NULL);
    g_popup_label = lv_label_create(g_popup_scr);
    lv_obj_set_style_text_font(g_popup_label,
                               g_popup_font != NULL ? g_popup_font : &lv_font_source_han_sans_sc_16_cjk,
                               0);
    lv_obj_center(g_popup_label);
}

/* 切换到提示页，显示当前通道，2s 后切回主界面 */
static void show_switch_page(void)
{
    char text[128];
    snprintf(text, sizeof(text), "当前通道: %s", channels[g_current]);

    lv_lock();
    lv_label_set_text(g_popup_label, text);
    lv_obj_set_style_border_width(g_popup_label, 2, 0);
    lv_obj_set_style_border_color(g_popup_label, lv_color_hex(0x0000ff), 0);
    lv_obj_set_style_bg_color(g_popup_label, lv_color_hex(0xeeeeee), 0);
    lv_obj_set_style_bg_opa(g_popup_label, LV_OPA_COVER, 0); // 不透明

    lv_obj_set_style_text_font(g_popup_label,
                               g_popup_font != NULL ? g_popup_font : &lv_font_source_han_sans_sc_16_cjk,
                               0);
    lv_screen_load(g_popup_scr);
    if (g_popup_timer != NULL) {
        lv_timer_reset(g_popup_timer);
    } else {
        g_popup_timer = lv_timer_create(popup_timer_cb, 2000, NULL);
        lv_timer_set_repeat_count(g_popup_timer, 1);
    }
    lv_unlock();
}
/*
* name : refresh_ui(void)
* func : 判断当前页面位置和选择的页面
* retval：void
* parm ：void
*/
static void refresh_ui(void)
{
    /* 界面由 LVGL 任务刷新，这里在 Socket 任务中调用，需加锁保证线程安全 */
    lv_lock();
    for (int i = 0; i < NCH; ++i) {
        char text[64];
        snprintf(text, sizeof(text), "%s%s",
                 channels[i],
                 (i == g_current) ? "  (当前)" : "");
        lv_label_set_text(g_row[i], text);

        /* 光标所在行：纯色底色高亮；其余行透明 */
        if (i == g_cursor) {
            lv_obj_set_style_bg_color(g_row[i], lv_color_hex(0xf6a821), 0);
            lv_obj_set_style_bg_opa(g_row[i], LV_OPA_COVER, 0);
        } else {
            lv_obj_set_style_bg_opa(g_row[i], LV_OPA_TRANSP, 0);
        }
    }

    char cur[128];
    /* 用 ASCII 冒号，避免全角标点在字库里缺字形显示为方框 */
    snprintf(cur, sizeof(cur), "当前通道: %s", channels[g_current]);
    lv_label_set_text(g_cur_label, cur);
    lv_unlock();
}

/* ---------------- 给客户端发送状态/应答 ---------------- */

static void send_state(void)
{
    char msg[64];
    sprintf(msg,"STATE %s %s", channels[g_cursor], channels[g_current]);
    SendClient(msg);
}

static void send_cursor(void)
{
    char msg[64];
    snprintf(msg, sizeof(msg), "CURSOR %s", channels[g_cursor]);
    SendClient(msg);
}

static void send_switched(void)
{
    char msg[64];
    snprintf(msg, sizeof(msg), "SWITCHED %s", channels[g_current]);
    SendClient(msg);
}

/* 在 channels[] 里按名字查找下标（忽略大小写），找不到返回 -1 */
static int find_channel(const char *name)
{
    for (int i = 0; i < NCH; ++i) {
        if (_stricmp(channels[i], name) == 0)
            return i;
    }
    return -1;
}

/*
* name : handle_command(const char *line)
* func : 处理客户端发来的一条指令，并按协议回复
*   UP      光标上移（循环）        -> CURSOR + STATE
*   DOWN    光标下移（循环）        -> CURSOR + STATE
*   OK      确认：当前通道=光标通道 -> STATE + SWITCHED
*   HDMI    一键跳转到 HDMI 通道    -> CURSOR + STATE + SWITCHED
*   SELECT:<通道名> 直接选定切换    -> CURSOR + STATE + SWITCHED
* retval：void
* parm ：line 指令字符串
*/
static void handle_command(const char *line)
{
    if (strcmp(line, "UP") == 0) {
        g_cursor = (g_cursor - 1 + NCH) % NCH;
        refresh_ui();
        send_cursor();
        send_state();
    } else if (strcmp(line, "DOWN") == 0) {
        g_cursor = (g_cursor + 1) % NCH;
        refresh_ui();
        send_cursor();
        send_state();
    } else if (strcmp(line, "OK") == 0) {
        g_current = g_cursor;
        refresh_ui();
        send_state();
        send_switched();
        show_switch_page();
    } else if (strcmp(line, "HDMI") == 0) {
        g_cursor = 0;
        g_current = 0;
        refresh_ui();
        send_cursor();
        send_state();
        send_switched();
        show_switch_page();
    } else if (strncmp(line, "SELECT:", 7) == 0) {
        /* 支持 "SELECT:AV" 形式，也兼容 SELECT=AV */
        const char *p = line + 7;
        if (*p == '=')
            p++;
        int idx = find_channel(p);
        if (idx < 0) {
            SendClient("ERROR UNKNOWN_CHANNEL");
            return;
        }
        g_cursor = idx;
        g_current = idx;
        refresh_ui();
        send_cursor();
        send_state();
        send_switched();
        show_switch_page();
    } else {
        SendClient("ERROR UNKNOWN_CMD");
        return;
    }

    printf("cmd: %s -> cursor=%s current=%s\n",
           line, channels[g_cursor], channels[g_current]);
}

void vAssertCalled(const char *file, int line)
{
    printf("ASSERT failed: %s:%d\n", file, line);
    for (;;) {
    }
}

/* LVGL 任务：只负责界面刷新 */
static void lvgl_task(void *param)
{
    (void)param;
    while (lv_display_get_default() != NULL) {
        lv_timer_handler();
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    /* 窗口关闭，退出进程 */
    exit(0);
}

/* Socket 任务：阻塞等待客户端接入 + 阻塞读取指令 */
static void socket_task(void *param)
{
    (void)param;

    WSADATA wsa;
    if (WsockInit(&wsa) != 0) {
        vTaskDelete(NULL);
        return;
    }
    SOCKET server = CreateListenSocket(PORT);
    if (server == INVALID_SOCKET) {
        WSACleanup();
        vTaskDelete(NULL);
        return;
    }

    char line[128];
    for (;;) {
        if (!ClientConnected()) {
            if (!AcceptClient(server))
                continue;
            /* 新客户端接入：立即同步一次完整状态，客户端显示“光标/当前通道” */
            send_state();
            printf("client state synced: cursor=%s current=%s\n",
                   channels[g_cursor], channels[g_current]);
        }

        if (RecvLine(line, sizeof(line))) {
            printf("recv: %s\n", line);
            handle_command(line);
        }
    }
}

int main(int argc, const char *argv[])
{
    /* 1. 启动 LVGL 窗口 */
    lv_init();

    lv_display_t *disp = lv_windows_create_display(L"通道切换", 320, 250,
                                                                100, false, true);
    if (!disp) {
        printf("窗口创建失败");
        return 1;
    }

    create_ui();
    refresh_ui();

    /* 2. 创建 FreeRTOS 任务：LVGL 界面刷新与 Socket 网络收发分开运行 */
    xTaskCreate(lvgl_task, "lvgl", 1024, NULL, 2, NULL);
    xTaskCreate(socket_task, "socket", 1024, NULL, 1, NULL);

    /* 3. 启动调度器 */
    vTaskStartScheduler();

    return 0;
}
