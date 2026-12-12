#include "display_ui.h"
#include "fonts/ui_fonts.h"
#include "pin_config.h"
#include <SPI.h>
#include <esp_heap_caps.h>
#include <lvgl.h>

DisplayType display(GxEPD2_750_T7(EPD_CS, EPD_DC, EPD_RST, EPD_BUSY));

namespace {
constexpr int32_t SCREEN_W = 800;
constexpr int32_t SCREEN_H = 480;
constexpr int32_t HEADER_H = 70;
constexpr int32_t BODY_H = SCREEN_H - HEADER_H; // 410
constexpr int32_t HALF_W = SCREEN_W / 2;         // 400

lv_disp_draw_buf_t g_drawBuf;
lv_disp_drv_t g_dispDrv;
lv_disp_t* g_disp = nullptr;
lv_color_t* g_frameBuf = nullptr;
bool g_partialRightPanel = false;

const char* weekdayZh(int wday) {
    static const char* kDays[7] = {
        "星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六"
    };
    if (wday < 0 || wday > 6) return "星期日";
    return kDays[wday];
}

void epdFlushCb(lv_disp_drv_t* drv, const lv_area_t* area, lv_color_t* color_p) {
    display.setRotation(0);
    display.setFullWindow();
    display.fillScreen(GxEPD_WHITE);

    const int32_t areaW = area->x2 - area->x1 + 1;
    for (int32_t y = area->y1; y <= area->y2; ++y) {
        const lv_color_t* row = color_p + (y - area->y1) * areaW;
        for (int32_t x = area->x1; x <= area->x2; ++x) {
            if (row[x - area->x1].full == 0) {
                display.drawPixel(x, y, GxEPD_BLACK);
            }
        }
    }

    display.display(g_partialRightPanel);
    lv_disp_flush_ready(drv);
}

void resetBoxStyle(lv_obj_t* obj) {
    lv_obj_remove_style_all(obj);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(obj, 0, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
}
} // namespace

void DisplayUI::begin(bool isTimerWake) {
    SPI.begin(EPD_SCK, -1, EPD_MOSI, EPD_CS);
    display.init(115200, !isTimerWake, 2, false);

    if (g_disp != nullptr) {
        return;
    }

    lv_init();

    const size_t pixelCount = static_cast<size_t>(SCREEN_W) * static_cast<size_t>(SCREEN_H);
    const size_t bufBytes = pixelCount * sizeof(lv_color_t);
    g_frameBuf = static_cast<lv_color_t*>(ps_malloc(bufBytes));
    if (!g_frameBuf) {
        g_frameBuf = static_cast<lv_color_t*>(malloc(bufBytes));
    }

    lv_disp_draw_buf_init(&g_drawBuf, g_frameBuf, nullptr, pixelCount);

    lv_disp_drv_init(&g_dispDrv);
    g_dispDrv.hor_res = SCREEN_W;
    g_dispDrv.ver_res = SCREEN_H;
    g_dispDrv.full_refresh = 1;
    g_dispDrv.flush_cb = epdFlushCb;
    g_dispDrv.draw_buf = &g_drawBuf;

    g_disp = lv_disp_drv_register(&g_dispDrv);
}

void DisplayUI::render(const DisplayData& data) {
    if (!g_disp || !g_frameBuf) {
        return;
    }
    g_partialRightPanel = data.partialRightPanel;

    const lv_color_t colBlack = lv_color_black();
    const lv_color_t colWhite = lv_color_white();

    lv_obj_t* scr = lv_scr_act();
    lv_obj_clean(scr);
    resetBoxStyle(scr);
    lv_obj_set_size(scr, SCREEN_W, SCREEN_H);
    lv_obj_set_style_bg_color(scr, colWhite, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(scr, 0, 0);

    // =========================================================================
    // A. Full-Width Top Header Bar (800 x 70, solid #000000 bg, #FFFFFF text)
    // =========================================================================
    lv_obj_t* header = lv_obj_create(scr);
    resetBoxStyle(header);
    lv_obj_set_size(header, SCREEN_W, HEADER_H);
    lv_obj_set_style_bg_color(header, colBlack, 0);
    lv_obj_set_style_bg_opa(header, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_left(header, 32, 0);
    lv_obj_set_style_pad_right(header, 32, 0);
    lv_obj_set_flex_flow(header, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(header, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    char ymBuf[24];
    snprintf(ymBuf, sizeof(ymBuf), "%d年%d月", data.year, data.month);

    lv_obj_t* lblYm = lv_label_create(header);
    resetBoxStyle(lblYm);
    lv_obj_set_style_text_font(lblYm, &font_header_32, 0);
    lv_obj_set_style_text_color(lblYm, colWhite, 0);
    lv_label_set_text(lblYm, ymBuf);

    char envBuf[32];
    if (data.hasEnvData) {
        snprintf(envBuf, sizeof(envBuf), "%.1f°C  %.0f%%", data.temperatureC, data.humidityPct);
    } else {
        snprintf(envBuf, sizeof(envBuf), "--°C  --%%");
    }

    lv_obj_t* lblEnv = lv_label_create(header);
    resetBoxStyle(lblEnv);
    lv_obj_add_flag(lblEnv, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_set_style_text_font(lblEnv, &lv_font_montserrat_32, 0);
    lv_obj_set_style_text_color(lblEnv, colWhite, 0);
    lv_label_set_text(lblEnv, envBuf);
    lv_obj_align(lblEnv, LV_ALIGN_CENTER, 0, 0);

    // Right Group: Battery percentage + 1-bit battery level icon
    lv_obj_t* batGroup = lv_obj_create(header);
    resetBoxStyle(batGroup);
    lv_obj_set_size(batGroup, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(batGroup, LV_OPA_TRANSP, 0);
    lv_obj_set_flex_flow(batGroup, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(batGroup, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(batGroup, 10, 0);

    int batPct = data.batteryPercent;
    if (batPct < 0) batPct = 0;
    if (batPct > 100) batPct = 100;

    char batBuf[8];
    snprintf(batBuf, sizeof(batBuf), "%d%%", batPct);

    lv_obj_t* lblBat = lv_label_create(batGroup);
    resetBoxStyle(lblBat);
    lv_obj_set_style_text_font(lblBat, &font_header_32, 0);
    lv_obj_set_style_text_color(lblBat, colWhite, 0);
    lv_label_set_text(lblBat, batBuf);

    lv_obj_t* batIcon = lv_obj_create(batGroup);
    resetBoxStyle(batIcon);
    lv_obj_set_size(batIcon, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(batIcon, LV_OPA_TRANSP, 0);
    lv_obj_set_flex_flow(batIcon, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(batIcon, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(batIcon, 0, 0);

    lv_obj_t* batBody = lv_obj_create(batIcon);
    resetBoxStyle(batBody);
    lv_obj_set_size(batBody, 40, 22);
    lv_obj_set_style_bg_opa(batBody, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(batBody, colWhite, 0);
    lv_obj_set_style_border_opa(batBody, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(batBody, 2, 0);
    lv_obj_set_style_pad_all(batBody, 3, 0);

    int fillW = (30 * batPct + 50) / 100;
    if (batPct > 0 && fillW < 2) fillW = 2;
    if (fillW > 30) fillW = 30;
    if (fillW > 0) {
        lv_obj_t* batFill = lv_obj_create(batBody);
        resetBoxStyle(batFill);
        lv_obj_set_size(batFill, fillW, 12);
        lv_obj_set_style_bg_color(batFill, colWhite, 0);
        lv_obj_set_style_bg_opa(batFill, LV_OPA_COVER, 0);
    }

    lv_obj_t* batNub = lv_obj_create(batIcon);
    resetBoxStyle(batNub);
    lv_obj_set_size(batNub, 4, 10);
    lv_obj_set_style_bg_color(batNub, colWhite, 0);
    lv_obj_set_style_bg_opa(batNub, LV_OPA_COVER, 0);

    const bool invertLeft = data.isHoliday || (data.wday == 0);

    // Public Holiday / Sunday white divider across left half (x = 0..400) at bottom of header
    if (invertLeft) {
        lv_obj_t* holDiv = lv_obj_create(header);
        resetBoxStyle(holDiv);
        lv_obj_add_flag(holDiv, LV_OBJ_FLAG_IGNORE_LAYOUT);
        lv_obj_set_size(holDiv, HALF_W, 3);
        lv_obj_set_pos(holDiv, 0, HEADER_H - 3);
        lv_obj_set_style_bg_color(holDiv, colWhite, 0);
        lv_obj_set_style_bg_opa(holDiv, LV_OPA_COVER, 0);
    }

    // =========================================================================
    // B. Main Body Split (800 x 410, 50/50 horizontal row)
    // =========================================================================
    lv_obj_t* body = lv_obj_create(scr);
    resetBoxStyle(body);
    lv_obj_set_size(body, SCREEN_W, BODY_H);
    lv_obj_set_style_bg_color(body, colWhite, 0);
    lv_obj_set_style_bg_opa(body, LV_OPA_COVER, 0);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(body, 0, 0);

    // -------------------------------------------------------------------------
    // Left Half (400 x 410): Date, Holiday/Solar Term & Simplified Lunar Panel
    // -------------------------------------------------------------------------
    const lv_color_t leftBg = invertLeft ? colBlack : colWhite;
    const lv_color_t leftFg = invertLeft ? colWhite : colBlack;

    lv_obj_t* leftPanel = lv_obj_create(body);
    resetBoxStyle(leftPanel);
    lv_obj_set_size(leftPanel, HALF_W, BODY_H);
    lv_obj_set_style_bg_color(leftPanel, leftBg, 0);
    lv_obj_set_style_bg_opa(leftPanel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(leftPanel, colBlack, 0);
    lv_obj_set_style_border_opa(leftPanel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(leftPanel, 3, 0);
    lv_obj_set_style_border_side(leftPanel, LV_BORDER_SIDE_RIGHT, 0);
    lv_obj_set_style_pad_top(leftPanel, 0, 0);
    lv_obj_set_style_pad_bottom(leftPanel, 20, 0);
    lv_obj_set_style_pad_left(leftPanel, 12, 0);
    lv_obj_set_style_pad_right(leftPanel, 12, 0);
    lv_obj_set_flex_flow(leftPanel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(leftPanel, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(leftPanel, 0, 0);

    // Top flex spacer: centers Weekday vertically between top bar and date
    lv_obj_t* wdayWrap = lv_obj_create(leftPanel);
    resetBoxStyle(wdayWrap);
    lv_obj_set_width(wdayWrap, LV_PCT(100));
    lv_obj_set_flex_grow(wdayWrap, 1);
    lv_obj_set_style_bg_opa(wdayWrap, LV_OPA_TRANSP, 0);
    lv_obj_set_flex_flow(wdayWrap, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(wdayWrap, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* lblWday = lv_label_create(wdayWrap);
    resetBoxStyle(lblWday);
    lv_obj_set_style_text_font(lblWday, &font_lunar_34, 0);
    lv_obj_set_style_text_color(lblWday, leftFg, 0);
    lv_obj_set_style_text_align(lblWday, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(lblWday, weekdayZh(data.wday));

    char dayBuf[8];
    snprintf(dayBuf, sizeof(dayBuf), "%d", data.day);

    lv_obj_t* lblDay = lv_label_create(leftPanel);
    resetBoxStyle(lblDay);
    lv_obj_set_style_text_font(lblDay, &font_day_230, 0);
    lv_obj_set_style_text_color(lblDay, leftFg, 0);
    lv_label_set_text(lblDay, dayBuf);

    // Bottom flex container for Holiday/Solar Term and Lunar Date
    lv_obj_t* bottomWrap = lv_obj_create(leftPanel);
    resetBoxStyle(bottomWrap);
    lv_obj_set_width(bottomWrap, LV_PCT(100));
    lv_obj_set_flex_grow(bottomWrap, 1);
    lv_obj_set_style_bg_opa(bottomWrap, LV_OPA_TRANSP, 0);
    lv_obj_set_flex_flow(bottomWrap, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(bottomWrap, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(bottomWrap, 8, 0);

    // Optional Holiday or Solar Term label
    String subText;
    if (data.isHoliday && !data.holidayName.isEmpty()) {
        subText = data.holidayName;
    } else if (!data.solarTerm.isEmpty()) {
        subText = data.solarTerm;
    }

    lv_obj_t* lblSub = lv_label_create(bottomWrap);
    resetBoxStyle(lblSub);
    lv_obj_set_width(lblSub, HALF_W - 28);
    lv_obj_set_style_text_font(lblSub, &font_lunar_34, 0);
    lv_obj_set_style_text_color(lblSub, leftFg, 0);
    lv_obj_set_style_text_align(lblSub, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(lblSub, LV_LABEL_LONG_WRAP);
    if (!subText.isEmpty()) {
        lv_label_set_text(lblSub, subText.c_str());
    } else {
        lv_obj_add_flag(lblSub, LV_OBJ_FLAG_HIDDEN);
    }

    // Simplified Lunar Date (Month + Day only, e.g., "十一月十五")
    lv_obj_t* lblLunar = lv_label_create(bottomWrap);
    resetBoxStyle(lblLunar);
    lv_obj_set_style_text_font(lblLunar, &font_lunar_34, 0);
    lv_obj_set_style_text_color(lblLunar, leftFg, 0);
    lv_obj_set_style_text_align(lblLunar, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(lblLunar, data.lunarDate.c_str());

    // -------------------------------------------------------------------------
    // Right Half (400 x 410): Dynamic Bus Route Flexbox (N = 1..5 rows)
    // -------------------------------------------------------------------------
    lv_obj_t* rightPanel = lv_obj_create(body);
    resetBoxStyle(rightPanel);
    lv_obj_set_size(rightPanel, HALF_W, BODY_H);
    lv_obj_set_style_bg_color(rightPanel, colWhite, 0);
    lv_obj_set_style_bg_opa(rightPanel, LV_OPA_COVER, 0);
    lv_obj_set_flex_flow(rightPanel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(rightPanel, 0, 0);

    size_t activeIdx[MAX_BUS_SLOTS];
    size_t activeCount = 0;
    for (size_t i = 0; i < MAX_BUS_SLOTS; ++i) {
        if (!data.slots[i].route.isEmpty()) {
            activeIdx[activeCount++] = i;
        }
    }

    for (size_t k = 0; k < activeCount; ++k) {
        const size_t idx = activeIdx[k];
        const BusRouteSlot& slot = data.slots[idx];
        const int etaMin = data.cachedEtas[idx];
        const int nextEtaMin = data.cachedNextEtas[idx];

        lv_obj_t* row = lv_obj_create(rightPanel);
        resetBoxStyle(row);
        lv_obj_set_width(row, LV_PCT(100));
        lv_obj_set_flex_grow(row, 1);
        lv_obj_set_style_bg_color(row, colWhite, 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        lv_obj_set_style_pad_left(row, 14, 0);
        lv_obj_set_style_pad_right(row, 14, 0);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

        // 2px solid #000000 bottom divider on rows 1 .. N-1
        if (k + 1 < activeCount) {
            lv_obj_set_style_border_color(row, colBlack, 0);
            lv_obj_set_style_border_opa(row, LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(row, 2, 0);
            lv_obj_set_style_border_side(row, LV_BORDER_SIDE_BOTTOM, 0);
        }

        // Column 1 (186px): Route Number + 6px gap + 1-char stopLabel (bottom-aligned)
        lv_obj_t* leftGrp = lv_obj_create(row);
        resetBoxStyle(leftGrp);
        lv_obj_set_size(leftGrp, 186, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(leftGrp, LV_OPA_TRANSP, 0);
        lv_obj_set_flex_flow(leftGrp, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(leftGrp, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(leftGrp, 6, 0);

        String routeUpper = slot.route;
        routeUpper.toUpperCase();

        lv_obj_t* lblRoute = lv_label_create(leftGrp);
        resetBoxStyle(lblRoute);
        lv_obj_set_style_text_font(lblRoute, &font_route_64, 0);
        lv_obj_set_style_text_color(lblRoute, colBlack, 0);
        lv_label_set_text(lblRoute, routeUpper.c_str());

        if (!slot.stopLabel.isEmpty()) {
            lv_obj_t* lblStop = lv_label_create(leftGrp);
            resetBoxStyle(lblStop);
            lv_obj_set_style_text_font(lblStop, &font_stop_34, 0);
            lv_obj_set_style_text_color(lblStop, colBlack, 0);
            lv_obj_set_style_pad_bottom(lblStop, 6, 0);
            lv_label_set_text(lblStop, slot.stopLabel.c_str());
        }

        // Column 2 (120px): Major ETA (digits or '?') + 4px gap + '分'
        lv_obj_t* centerGrp = lv_obj_create(row);
        resetBoxStyle(centerGrp);
        lv_obj_set_size(centerGrp, 120, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(centerGrp, LV_OPA_TRANSP, 0);
        lv_obj_set_flex_flow(centerGrp, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(centerGrp, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(centerGrp, 4, 0);

        String etaStr = (data.isSleeping || etaMin < 0) ? "?" : String(etaMin);

        lv_obj_t* lblEta = lv_label_create(centerGrp);
        resetBoxStyle(lblEta);
        lv_obj_set_style_text_font(lblEta, &font_route_64, 0);
        lv_obj_set_style_text_color(lblEta, colBlack, 0);
        lv_label_set_text(lblEta, etaStr.c_str());

        lv_obj_t* lblUnit = lv_label_create(centerGrp);
        resetBoxStyle(lblUnit);
        lv_obj_set_style_text_font(lblUnit, &font_stop_34, 0);
        lv_obj_set_style_text_color(lblUnit, colBlack, 0);
        lv_obj_set_style_pad_bottom(lblUnit, 6, 0);
        lv_label_set_text(lblUnit, "分");

        // Column 3 (66px): Next bus arrival in minutes (smaller font, right-aligned)
        lv_obj_t* rightCol = lv_obj_create(row);
        resetBoxStyle(rightCol);
        lv_obj_set_size(rightCol, 66, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(rightCol, LV_OPA_TRANSP, 0);
        lv_obj_set_flex_flow(rightCol, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(rightCol, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

        String nextEtaStr = (data.isSleeping || nextEtaMin < 0) ? "-" : (String(nextEtaMin) + "m");

        lv_obj_t* lblNextEta = lv_label_create(rightCol);
        resetBoxStyle(lblNextEta);
        lv_obj_set_style_text_font(lblNextEta, &lv_font_montserrat_24, 0);
        lv_obj_set_style_text_color(lblNextEta, colBlack, 0);
        lv_label_set_text(lblNextEta, nextEtaStr.c_str());
    }

    // Force immediate synchronous LVGL layout + render + flush to e-ink panel
    lv_obj_update_layout(scr);
    lv_refr_now(g_disp);
}

void DisplayUI::hibernate() {
    display.hibernate();
}
