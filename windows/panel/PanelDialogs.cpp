#include "PanelState.h"
#include <cwchar>
#include <thread>

namespace panel_ui {

DialogState dialogs{};

// --- Direct Port Popover ---

void applyPortFromPopover() {
    if (!dialogs.portWindow || dialogs.portApplying)
        return;
    auto txt = getText(dialogs.portEdit);
    wchar_t *end = nullptr;
    auto portVal = std::wcstoul(txt.c_str(), &end, 10);
    if (txt.empty() || *end != L'\0' || portVal < 1024 || portVal > 65535 || portVal == 7443 || portVal == 17581) {
        dialogs.portHintText = T(tv::i18n::Key::DirectInvalidPort);
        dialogs.portHintError = true;
        InvalidateRect(dialogs.portWindow, nullptr, FALSE);
        return;
    }
    if (portVal == model.directPort) {
        DestroyWindow(dialogs.portWindow);
        return;
    }
    dialogs.portApplying = true;
    model.directPort = portVal;
    render();
    DestroyWindow(dialogs.portWindow);
    auto doc = tv::MutJsonDoc::object();
    doc.root().set("port", int(portVal));
    sendDirectAction(doc.dump());
}

namespace {

void drawPrimaryPopoverButton(const DRAWITEMSTRUCT &d) {
    ensureD2D();
    if (!theme.d2dRT) return;
    RECT r = d.rcItem;
    int bw = std::max(1L, r.right - r.left), bh = std::max(1L, r.bottom - r.top);
    HDC mem = CreateCompatibleDC(d.hDC);
    HBITMAP bmp = CreateCompatibleBitmap(d.hDC, bw, bh);
    auto oldBmp = SelectObject(mem, bmp);
    RECT lr{0, 0, bw, bh};

    theme.d2dRT->BindDC(mem, &lr);
    theme.d2dRT->BeginDraw();
    theme.d2dRT->SetTransform(D2D1::Matrix3x2F::Identity());
    theme.d2dRT->Clear(d2dColor(theme.card));

    bool hot = (d.hwndItem == hotButton);
    bool pressed = (d.itemState & ODS_SELECTED) != 0;
    COLORREF topC = pressed ? RGB(32, 96, 212) : hot ? RGB(48, 120, 242) : RGB(45, 117, 240);
    COLORREF botC = pressed ? RGB(40, 106, 224) : hot ? RGB(66, 138, 252) : RGB(58, 130, 246);
    fillGradientButton(0.0f, 0.0f, float(bw), float(bh), pxf(8.0f), topC, botC, pressed ? 0.08f : 0.16f);
    drawText(getText(d.hwndItem), theme.fmtSemiBold.Get(), 0.0f, 0.0f, float(bw), float(bh), theme.accentText,
             DWRITE_TEXT_ALIGNMENT_CENTER);
    theme.d2dRT->EndDraw();

    BitBlt(d.hDC, r.left, r.top, bw, bh, mem, 0, 0, SRCCOPY);
    if ((d.itemState & ODS_FOCUS) && !(d.itemState & ODS_NOFOCUSRECT)) {
        RECT focus = r;
        InflateRect(&focus, -px(4), -px(4));
        DrawFocusRect(d.hDC, &focus);
    }
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

void applyPopoverDwmStyle(HWND w) {
    BOOL dark = theme.darkMode ? TRUE : FALSE;
    DwmSetWindowAttribute(w, 20, &dark, sizeof dark);
    DWORD corner = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(w, 33, &corner, sizeof corner);
    COLORREF border = theme.line;
    DwmSetWindowAttribute(w, 34, &border, sizeof border);
}

void paintPortPopover(HWND w) {
    ensureD2D();
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(w, &ps);
    RECT cr{};
    GetClientRect(w, &cr);
    int cw = std::max(1L, cr.right), ch = std::max(1L, cr.bottom);
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, cw, ch);
    auto oldBmp = SelectObject(mem, bmp);

    if (theme.d2dRT) {
        RECT lr{0, 0, cw, ch};
        theme.d2dRT->BindDC(mem, &lr);
        theme.d2dRT->BeginDraw();
        theme.d2dRT->SetTransform(D2D1::Matrix3x2F::Identity());
        theme.d2dRT->Clear(d2dColor(theme.card));

        float pad = pxf(14.0f);
        drawText(T(tv::i18n::Key::DirectPortPopoverTitle), theme.fmtSemiBold.Get(), pad, pxf(12.0f),
                 float(cw) - pad * 2.0f, pxf(18.0f), theme.ink);

        // Rounded frame behind portEdit
        fillRoundRect(pad, pxf(36.0f), pxf(122.0f), pxf(28.0f), pxf(7.0f), theme.bg, theme.line, 1.0f, 1.0f);

        std::wstring hint = dialogs.portHintText.empty() ? T(tv::i18n::Key::DirectPortHint) : dialogs.portHintText;
        if (theme.dwFactory && theme.fmtSmall) {
            ComPtr<IDWriteTextLayout> layout;
            if (SUCCEEDED(theme.dwFactory->CreateTextLayout(hint.c_str(), UINT32(hint.size()), theme.fmtSmall.Get(),
                                                            float(cw) - pad * 2.0f, pxf(34.0f), &layout))) {
                layout->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
                auto br = makeBrush(dialogs.portHintError ? RGB(224, 68, 62) : theme.muted);
                theme.d2dRT->DrawTextLayout(D2D1::Point2F(pad, pxf(72.0f)), layout.Get(), br.Get(),
                                            D2D1_DRAW_TEXT_OPTIONS_CLIP);
            }
        }
        theme.d2dRT->EndDraw();
    }

    BitBlt(dc, 0, 0, cw, ch, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(w, &ps);
}

void layoutPortControls(HWND w, int s) {
    auto dpx = [s](int n) { return MulDiv(n, s * theme.textScale, 9600); };
    HFONT nextMono = CreateFontW(-dpx(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_NATURAL_QUALITY, DEFAULT_PITCH,
                                 L"Consolas");
    if (nextMono) {
        if (dialogs.portEdit) SendMessageW(dialogs.portEdit, WM_SETFONT, (WPARAM)nextMono, TRUE);
        if (dialogs.portMonoFont) DeleteObject(dialogs.portMonoFont);
        dialogs.portMonoFont = nextMono;
    }
    auto mv = [&](HWND h, int x, int y, int cw, int ch) {
        if (h) MoveWindow(h, dpx(x), dpx(y), dpx(cw), dpx(ch), TRUE);
    };
    mv(dialogs.portEdit, 21, 41, 108, 18);
    mv(dialogs.portApplyBtn, 144, 36, 90, 28);
    InvalidateRect(w, nullptr, TRUE);
}
} // namespace

LRESULT CALLBACK portProc(HWND w, UINT msg, WPARAM a, LPARAM b) {
    switch (msg) {
    case WM_CREATE: {
        applyPopoverDwmStyle(w);
        auto curPort = std::to_wstring(model.directPort);
        dialogs.portEdit = CreateWindowExW(0, L"EDIT", curPort.c_str(),
                                           WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL,
                                           0, 0, 1, 1, w, (HMENU)(INT_PTR)PortEdit, GetModuleHandleW(nullptr), nullptr);
        dialogs.portApplyBtn = CreateWindowExW(0, L"BUTTON", T(tv::i18n::Key::DirectApplyBtn).c_str(),
                                               WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 1, 1, w,
                                               (HMENU)(INT_PTR)PortApply, GetModuleHandleW(nullptr), nullptr);
        SetWindowSubclass(dialogs.portApplyBtn, hoverProc, 1, 0);
        layoutPortControls(w, GetDpiForWindow(w));
        SendMessageW(dialogs.portEdit, EM_SETSEL, 0, -1);
        SetFocus(dialogs.portEdit);
        return 0;
    }
    case WM_DPICHANGED: {
        auto r = reinterpret_cast<const RECT *>(b);
        SetWindowPos(w, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER);
        layoutPortControls(w, HIWORD(a));
        return 0;
    }
    case WM_CTLCOLOREDIT: {
        SetBkColor((HDC)a, theme.bg);
        SetTextColor((HDC)a, theme.ink);
        return (LRESULT)theme.surfaceBrush;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        paintPortPopover(w);
        return 0;
    case WM_DRAWITEM:
        drawPrimaryPopoverButton(*(DRAWITEMSTRUCT *)b);
        return TRUE;
    case WM_ACTIVATE:
        if (LOWORD(a) == WA_INACTIVE) {
            DestroyWindow(w);
            return 0;
        }
        break;
    case WM_COMMAND:
        if (LOWORD(a) == PortApply && HIWORD(a) == BN_CLICKED) {
            applyPortFromPopover();
            return 0;
        }
        break;
    case WM_DESTROY:
        if (dialogs.portMonoFont) { DeleteObject(dialogs.portMonoFont); dialogs.portMonoFont = nullptr; }
        dialogs.portEdit = nullptr;
        dialogs.portApplyBtn = nullptr;
        dialogs.portWindow = nullptr;
        return 0;
    }
    return DefWindowProcW(w, msg, a, b);
}

void openPortPopover() {
    if (dialogs.portWindow) {
        DestroyWindow(dialogs.portWindow);
        return;
    }
    dialogs.portApplying = false;
    dialogs.portHintText.clear();
    dialogs.portHintError = false;
    RECT pr = controlScreenRect(DirPortPill);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(MonitorFromWindow(mainWindow, MONITOR_DEFAULTTONEAREST), &mi);
    int w = px(248), h = px(110);
    int x = std::clamp<int>(pr.left, mi.rcWork.left + 6, mi.rcWork.right - w - 6);
    int y = pr.bottom + px(6);
    if (y + h > mi.rcWork.bottom - 6)
        y = std::max<int>(mi.rcWork.top + 6, pr.top - h - px(6));
    dialogs.portWindow = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, portClass, L"", WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN,
                                         x, y, w, h, mainWindow, nullptr, GetModuleHandleW(nullptr), nullptr);
}

// --- Virtual Display Driver Install Dialog ---

namespace {
void paintVddDialog(HWND w) {
    ensureD2D();
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(w, &ps);
    RECT cr{};
    GetClientRect(w, &cr);
    int cw = std::max(1L, cr.right), ch = std::max(1L, cr.bottom);
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, cw, ch);
    auto oldBmp = SelectObject(mem, bmp);

    if (theme.d2dRT) {
        RECT lr{0, 0, cw, ch};
        theme.d2dRT->BindDC(mem, &lr);
        theme.d2dRT->BeginDraw();
        theme.d2dRT->SetTransform(D2D1::Matrix3x2F::Identity());
        theme.d2dRT->Clear(d2dColor(theme.card));

        auto edgeBr = makeBrush(theme.line, theme.highContrast ? 1.0f : theme.darkMode ? 0.85f : 1.0f);
        theme.d2dRT->DrawRectangle(D2D1::RectF(0.5f, 0.5f, float(cw) - 0.5f, float(ch) - 0.5f), edgeBr.Get(), 1.0f);

        float iconSz = pxf(38.0f);
        drawBrandIcon(pxf(20.0f), pxf(20.0f), iconSz, iconSz);

        float textX = pxf(72.0f);
        float textW = float(cw) - textX - pxf(20.0f);
        drawText(T(tv::i18n::Key::VddDialogTitle), theme.fmtHost.Get(), textX, pxf(18.0f), textW, pxf(22.0f), theme.ink);

        ComPtr<IDWriteTextLayout> bodyLayout;
        auto bodyStr = T(tv::i18n::Key::VddDialogBody);
        if (theme.fmtRegular &&
            SUCCEEDED(theme.dwFactory->CreateTextLayout(bodyStr.c_str(), UINT32(bodyStr.size()),
                                                        theme.fmtRegular.Get(), textW, pxf(48.0f), &bodyLayout))) {
            bodyLayout->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
            bodyLayout->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, pxf(18.5f), pxf(14.5f));
            auto br = makeBrush(theme.muted);
            theme.d2dRT->DrawTextLayout(D2D1::Point2F(textX, pxf(44.0f)), bodyLayout.Get(), br.Get(),
                                        D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }

        auto statusStr = dialogs.vddStatusLbl ? getText(dialogs.vddStatusLbl) : L"";
        if (!statusStr.empty()) {
            float statusW = dialogs.vddBusy ? (float(cw) - pxf(40.0f)) : (float(cw) - pxf(230.0f));
            drawText(statusStr, theme.fmtSmall.Get(), pxf(20.0f), pxf(102.0f), statusW, pxf(24.0f), theme.accent);
        }

        theme.d2dRT->EndDraw();
    }

    BitBlt(dc, 0, 0, cw, ch, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(w, &ps);
}

void drawVddButton(const DRAWITEMSTRUCT &d) {
    ensureD2D();
    if (!theme.d2dRT) return;
    RECT r = d.rcItem;
    int bw = std::max(1L, r.right - r.left), bh = std::max(1L, r.bottom - r.top);
    HDC mem = CreateCompatibleDC(d.hDC);
    HBITMAP bmp = CreateCompatibleBitmap(d.hDC, bw, bh);
    auto oldBmp = SelectObject(mem, bmp);
    RECT lr{0, 0, bw, bh};

    theme.d2dRT->BindDC(mem, &lr);
    theme.d2dRT->BeginDraw();
    theme.d2dRT->SetTransform(D2D1::Matrix3x2F::Identity());
    theme.d2dRT->Clear(d2dColor(theme.card));

    bool primary = (d.CtlID == VddInstall);
    bool hot = (d.hwndItem == hotButton);
    bool pressed = (d.itemState & ODS_SELECTED) != 0;
    bool enabled = !(d.itemState & ODS_DISABLED);
    COLORREF fg = !enabled ? theme.muted : primary ? theme.accentText : theme.ink;

    if (primary && enabled) {
        COLORREF topC = pressed ? RGB(32, 96, 212) : hot ? RGB(48, 120, 242) : RGB(45, 117, 240);
        COLORREF botC = pressed ? RGB(40, 106, 224) : hot ? RGB(66, 138, 252) : RGB(58, 130, 246);
        fillGradientButton(0.0f, 0.0f, float(bw), float(bh), pxf(8.0f), topC, botC, pressed ? 0.08f : 0.16f);
    } else {
        COLORREF fill = !enabled ? theme.bg : pressed ? theme.tint : hot ? theme.btnHover : theme.bg;
        COLORREF edge = !enabled ? theme.line : hot ? theme.muted : theme.line;
        fillRoundRect(0.0f, 0.0f, float(bw), float(bh), pxf(8.0f), fill, edge, 1.0f, 1.0f);
    }
    drawText(getText(d.hwndItem), theme.fmtSemiBold.Get(), 0.0f, 0.0f, float(bw), float(bh), fg,
             DWRITE_TEXT_ALIGNMENT_CENTER);
    theme.d2dRT->EndDraw();

    BitBlt(d.hDC, r.left, r.top, bw, bh, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

void layoutVddControls(HWND w, int s) {
    auto dpx = [s](int n) { return MulDiv(n, s * theme.textScale, 9600); };
    RECT cr{};
    GetClientRect(w, &cr);
    int cw = cr.right, ch = cr.bottom;
    int btnH = dpx(32), pad = dpx(20), gap = dpx(8);
    int installW = dpx(104), cancelW = dpx(78);
    int btnY = ch - pad - btnH;
    if (dialogs.vddInstallBtn) MoveWindow(dialogs.vddInstallBtn, cw - pad - installW, btnY, installW, btnH, TRUE);
    if (dialogs.vddCancelBtn) MoveWindow(dialogs.vddCancelBtn, cw - pad - installW - gap - cancelW, btnY, cancelW, btnH, TRUE);
    InvalidateRect(w, nullptr, TRUE);
}
} // namespace

LRESULT CALLBACK vddProc(HWND w, UINT msg, WPARAM a, LPARAM b) {
    switch (msg) {
    case WM_CREATE: {
        BOOL dark = theme.darkMode ? TRUE : FALSE;
        DwmSetWindowAttribute(w, 20, &dark, sizeof dark);
        DWORD corner = 2; // DWMWCP_ROUND
        DwmSetWindowAttribute(w, 33, &corner, sizeof corner);

        dialogs.vddStatusLbl = CreateWindowExW(0, L"STATIC", L"", WS_CHILD, 0, 0, 1, 1, w, nullptr,
                                               GetModuleHandleW(nullptr), nullptr);
        dialogs.vddCancelBtn = CreateWindowExW(0, L"BUTTON", T(tv::i18n::Key::VddCancelBtn).c_str(),
                                               WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 1, 1, w,
                                               (HMENU)(INT_PTR)VddCancel, GetModuleHandleW(nullptr), nullptr);
        dialogs.vddInstallBtn = CreateWindowExW(0, L"BUTTON", T(tv::i18n::Key::VddInstallBtn).c_str(),
                                                WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 1, 1, w,
                                                (HMENU)(INT_PTR)VddInstall, GetModuleHandleW(nullptr), nullptr);
        SetWindowSubclass(dialogs.vddCancelBtn, hoverProc, 1, 0);
        SetWindowSubclass(dialogs.vddInstallBtn, hoverProc, 1, 0);
        layoutVddControls(w, GetDpiForWindow(w));
        return 0;
    }
    case WM_NCHITTEST: {
        LRESULT hit = DefWindowProcW(w, msg, a, b);
        return hit == HTCLIENT ? HTCAPTION : hit;
    }
    case WM_SIZE:
        layoutVddControls(w, GetDpiForWindow(w));
        return 0;
    case WM_DPICHANGED: {
        auto r = reinterpret_cast<const RECT *>(b);
        SetWindowPos(w, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER);
        layoutVddControls(w, HIWORD(a));
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        paintVddDialog(w);
        return 0;
    case WM_DRAWITEM:
        drawVddButton(*(DRAWITEMSTRUCT *)b);
        return TRUE;
    case WM_COMMAND: {
        int id = LOWORD(a), code = HIWORD(a);
        if (code != BN_CLICKED)
            break;
        if (id == VddCancel && !dialogs.vddBusy) {
            DestroyWindow(w);
            return 0;
        }
        if (id == VddInstall && !dialogs.vddBusy) {
            dialogs.vddBusy = true;
            EnableWindow(dialogs.vddInstallBtn, FALSE);
            EnableWindow(dialogs.vddCancelBtn, FALSE);
            ShowWindow(dialogs.vddInstallBtn, SW_HIDE);
            ShowWindow(dialogs.vddCancelBtn, SW_HIDE);
            SetWindowTextW(dialogs.vddStatusLbl, T(tv::i18n::Key::VddDownloading).c_str());
            InvalidateRect(w, nullptr, FALSE);
            UpdateWindow(w);
            HWND owner = mainWindow;
            HWND dlg = w;
            std::thread([owner, dlg] {
                auto res = std::make_unique<tv::vdd::InstallResult>(
                    tv::vdd::downloadAndInstallDriver(dlg, 1920, 1080, true, [owner](const std::string &stage) {
                        WPARAM code = (stage == "downloading") ? 0 : (stage == "verifying") ? 1 : 2;
                        PostMessageW(owner, vddStageMsg, code, 0);
                    }));
                if (PostMessageW(owner, vddInstallDone, 0, (LPARAM)res.get()))
                    res.release();
            }).detach();
            return 0;
        }
        break;
    }
    case WM_CLOSE:
        if (dialogs.vddBusy)
            return 0;
        DestroyWindow(w);
        return 0;
    case WM_DESTROY:
        dialogs.vddStatusLbl = nullptr;
        dialogs.vddInstallBtn = nullptr;
        dialogs.vddCancelBtn = nullptr;
        dialogs.vddWindow = nullptr;
        return 0;
    }
    return DefWindowProcW(w, msg, a, b);
}

void openVddDialog() {
    if (dialogs.vddWindow) {
        SetForegroundWindow(dialogs.vddWindow);
        return;
    }
    RECT r{};
    GetWindowRect(mainWindow, &r);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(MonitorFromWindow(mainWindow, MONITOR_DEFAULTTONEAREST), &mi);
    int w = std::min<int>(px(372), mi.rcWork.right - mi.rcWork.left);
    int h = std::min<int>(px(148), mi.rcWork.bottom - mi.rcWork.top);
    int x = std::clamp<int>((r.left + r.right - w) / 2, mi.rcWork.left, mi.rcWork.right - w);
    int y = std::clamp<int>((r.top + r.bottom - h) / 2, mi.rcWork.top, mi.rcWork.bottom - h);
    dialogs.vddWindow = CreateWindowExW(WS_EX_TOOLWINDOW, vddClass, L"",
                                        WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN, x, y, w, h, mainWindow, nullptr,
                                        GetModuleHandleW(nullptr), nullptr);
}

// --- IP Access Allow-list Dialog ---

namespace {

std::wstring wlTrim(const std::wstring &s) {
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == L' ' || s[b] == L'\t' || s[b] == L'\r')) ++b;
    while (e > b && (s[e - 1] == L' ' || s[e - 1] == L'\t' || s[e - 1] == L'\r')) --e;
    return s.substr(b, e - b);
}

void paintWhitelistDialog(HWND w) {
    ensureD2D();
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(w, &ps);
    RECT cr{};
    GetClientRect(w, &cr);
    int cw = std::max(1L, cr.right), ch = std::max(1L, cr.bottom);
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, cw, ch);
    auto oldBmp = SelectObject(mem, bmp);

    if (theme.d2dRT) {
        RECT lr{0, 0, cw, ch};
        theme.d2dRT->BindDC(mem, &lr);
        theme.d2dRT->BeginDraw();
        theme.d2dRT->SetTransform(D2D1::Matrix3x2F::Identity());
        theme.d2dRT->Clear(d2dColor(theme.card));

        auto edgeBr = makeBrush(theme.line, theme.highContrast ? 1.0f : theme.darkMode ? 0.85f : 1.0f);
        theme.d2dRT->DrawRectangle(D2D1::RectF(0.5f, 0.5f, float(cw) - 0.5f, float(ch) - 0.5f), edgeBr.Get(), 1.0f);

        float pad = pxf(20.0f);
        drawText(T(tv::i18n::Key::WhitelistTitle), theme.fmtHost.Get(), pad, pxf(14.0f),
                 float(cw) - pad * 2.0f, pxf(22.0f), theme.ink);

        auto hint = T(tv::i18n::Key::WhitelistHint);
        ComPtr<IDWriteTextLayout> hintLayout;
        if (theme.fmtSmall && theme.dwFactory &&
            SUCCEEDED(theme.dwFactory->CreateTextLayout(hint.c_str(), UINT32(hint.size()), theme.fmtSmall.Get(),
                                                        float(cw) - pad * 2.0f, pxf(44.0f), &hintLayout))) {
            hintLayout->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
            hintLayout->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, pxf(15.5f), pxf(12.0f));
            auto br = makeBrush(theme.muted);
            theme.d2dRT->DrawTextLayout(D2D1::Point2F(pad, pxf(40.0f)), hintLayout.Get(), br.Get(),
                                        D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }

        if (!dialogs.whitelistError.empty()) {
            drawText(dialogs.whitelistError, theme.fmtSmall.Get(), pad, pxf(226.0f),
                     float(cw) - pad * 2.0f, pxf(16.0f), RGB(224, 68, 62));
        }
        theme.d2dRT->EndDraw();
    }

    BitBlt(dc, 0, 0, cw, ch, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(w, &ps);
}

void drawWhitelistToggle(const DRAWITEMSTRUCT &d) {
    ensureD2D();
    if (!theme.d2dRT) return;
    RECT r = d.rcItem;
    int bw = std::max(1L, r.right - r.left), bh = std::max(1L, r.bottom - r.top);
    HDC mem = CreateCompatibleDC(d.hDC);
    HBITMAP bmp = CreateCompatibleBitmap(d.hDC, bw, bh);
    auto oldBmp = SelectObject(mem, bmp);
    RECT lr{0, 0, bw, bh};
    theme.d2dRT->BindDC(mem, &lr);
    theme.d2dRT->BeginDraw();
    theme.d2dRT->SetTransform(D2D1::Matrix3x2F::Identity());
    theme.d2dRT->Clear(d2dColor(theme.card));

    bool hot = (d.hwndItem == hotButton);
    float boxSz = pxf(15.0f);
    drawCheckbox(0.0f, (float(bh) - boxSz) * 0.5f, boxSz, dialogs.whitelistEnabled, hot, true);
    drawText(getText(d.hwndItem), theme.fmtRegular.Get(), boxSz + pxf(9.0f), 0.0f,
             float(bw) - boxSz - pxf(9.0f), float(bh), theme.ink);
    theme.d2dRT->EndDraw();

    BitBlt(d.hDC, r.left, r.top, bw, bh, mem, 0, 0, SRCCOPY);
    if (d.itemState & ODS_FOCUS) {
        RECT f = r;
        InflateRect(&f, -px(2), -px(2));
        DrawFocusRect(d.hDC, &f);
    }
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

void drawWhitelistButton(const DRAWITEMSTRUCT &d) {
    ensureD2D();
    if (!theme.d2dRT) return;
    RECT r = d.rcItem;
    int bw = std::max(1L, r.right - r.left), bh = std::max(1L, r.bottom - r.top);
    HDC mem = CreateCompatibleDC(d.hDC);
    HBITMAP bmp = CreateCompatibleBitmap(d.hDC, bw, bh);
    auto oldBmp = SelectObject(mem, bmp);
    RECT lr{0, 0, bw, bh};
    theme.d2dRT->BindDC(mem, &lr);
    theme.d2dRT->BeginDraw();
    theme.d2dRT->SetTransform(D2D1::Matrix3x2F::Identity());
    theme.d2dRT->Clear(d2dColor(theme.card));

    bool primary = (d.CtlID == WlSave);
    bool hot = (d.hwndItem == hotButton);
    bool pressed = (d.itemState & ODS_SELECTED) != 0;
    bool enabled = !(d.itemState & ODS_DISABLED);
    COLORREF fg = !enabled ? theme.muted : primary ? theme.accentText : theme.ink;
    if (primary && enabled) {
        COLORREF topC = pressed ? RGB(32, 96, 212) : hot ? RGB(48, 120, 242) : RGB(45, 117, 240);
        COLORREF botC = pressed ? RGB(40, 106, 224) : hot ? RGB(66, 138, 252) : RGB(58, 130, 246);
        fillGradientButton(0.0f, 0.0f, float(bw), float(bh), pxf(8.0f), topC, botC, pressed ? 0.08f : 0.16f);
    } else {
        COLORREF fill = !enabled ? theme.bg : pressed ? theme.tint : hot ? theme.btnHover : theme.bg;
        COLORREF edge = !enabled ? theme.line : hot ? theme.muted : theme.line;
        fillRoundRect(0.0f, 0.0f, float(bw), float(bh), pxf(8.0f), fill, edge, 1.0f, 1.0f);
    }
    drawText(getText(d.hwndItem), theme.fmtSemiBold.Get(), 0.0f, 0.0f, float(bw), float(bh), fg,
             DWRITE_TEXT_ALIGNMENT_CENTER);
    theme.d2dRT->EndDraw();

    BitBlt(d.hDC, r.left, r.top, bw, bh, mem, 0, 0, SRCCOPY);
    if ((d.itemState & ODS_FOCUS) && !(d.itemState & ODS_NOFOCUSRECT)) {
        RECT f = r;
        InflateRect(&f, -px(4), -px(4));
        DrawFocusRect(d.hDC, &f);
    }
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

void layoutWhitelistControls(HWND w, int s) {
    auto dpx = [s](int n) { return MulDiv(n, s * theme.textScale, 9600); };
    HFONT nextMono = CreateFontW(-dpx(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_NATURAL_QUALITY, DEFAULT_PITCH,
                                 L"Consolas");
    if (nextMono) {
        if (dialogs.whitelistEdit) SendMessageW(dialogs.whitelistEdit, WM_SETFONT, (WPARAM)nextMono, TRUE);
        if (dialogs.whitelistMonoFont) DeleteObject(dialogs.whitelistMonoFont);
        dialogs.whitelistMonoFont = nextMono;
    }
    RECT cr{};
    GetClientRect(w, &cr);
    int cw = cr.right;
    int pad = dpx(20), btnH = dpx(30), gap = dpx(8);
    int saveW = dpx(80), cancelW = dpx(80);
    int btnY = cr.bottom - pad - btnH;
    if (dialogs.whitelistEnableBtn)
        MoveWindow(dialogs.whitelistEnableBtn, pad, dpx(86), cw - pad * 2, dpx(24), TRUE);
    if (dialogs.whitelistEdit)
        MoveWindow(dialogs.whitelistEdit, pad, dpx(118), cw - pad * 2, dpx(104), TRUE);
    if (dialogs.whitelistSaveBtn)
        MoveWindow(dialogs.whitelistSaveBtn, cw - pad - saveW, btnY, saveW, btnH, TRUE);
    if (dialogs.whitelistCancelBtn)
        MoveWindow(dialogs.whitelistCancelBtn, cw - pad - saveW - gap - cancelW, btnY, cancelW, btnH, TRUE);
    InvalidateRect(w, nullptr, TRUE);
}

void applyWhitelistFromDialog(HWND w) {
    if (dialogs.whitelistSaving) return;
    const std::wstring txt = getText(dialogs.whitelistEdit);
    std::vector<std::string> rules;
    size_t pos = 0;
    while (pos <= txt.size()) {
        size_t nl = txt.find(L'\n', pos);
        std::wstring line = wlTrim(nl == std::wstring::npos ? txt.substr(pos) : txt.substr(pos, nl - pos));
        if (!line.empty()) {
            if (line.find_first_not_of(L"0123456789abcdefABCDEF.:/") != std::wstring::npos) {
                dialogs.whitelistError =
                    tv::i18n::format(T(tv::i18n::Key::WhitelistInvalidRule), L"{rule}", line);
                InvalidateRect(w, nullptr, FALSE);
                return;
            }
            rules.push_back(tv::i18n::toUtf8(line));
        }
        if (nl == std::wstring::npos) break;
        pos = nl + 1;
    }
    dialogs.whitelistSaving = true;
    auto err = postWhitelist(dialogs.whitelistEnabled, rules);
    dialogs.whitelistSaving = false;
    if (err) {
        dialogs.whitelistError = *err;
        InvalidateRect(w, nullptr, FALSE);
        return;
    }
    dialogs.whitelistError.clear();
    DestroyWindow(w);
    render();
}

} // namespace

LRESULT CALLBACK whitelistProc(HWND w, UINT msg, WPARAM a, LPARAM b) {
    switch (msg) {
    case WM_CREATE: {
        applyPopoverDwmStyle(w);
        auto cfg = fetchWhitelist();
        dialogs.whitelistEnabled = cfg ? cfg->enabled : false;
        dialogs.whitelistError.clear();
        dialogs.whitelistSaving = false;
        std::wstring text;
        if (cfg) {
            for (size_t i = 0; i < cfg->rules.size(); ++i) {
                if (i) text += L"\r\n";
                text += tv::i18n::toWide(cfg->rules[i]);
            }
        } else {
            dialogs.whitelistError = L"Could not load allow-list";
        }
        dialogs.whitelistEnableBtn = CreateWindowExW(0, L"BUTTON", T(tv::i18n::Key::WhitelistEnableLabel).c_str(),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 1, 1, w, (HMENU)(INT_PTR)WlEnable,
            GetModuleHandleW(nullptr), nullptr);
        dialogs.whitelistEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", text.c_str(),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN,
            0, 0, 1, 1, w, (HMENU)(INT_PTR)WlEdit, GetModuleHandleW(nullptr), nullptr);
        dialogs.whitelistCancelBtn = CreateWindowExW(0, L"BUTTON", T(tv::i18n::Key::WhitelistCancelBtn).c_str(),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 1, 1, w, (HMENU)(INT_PTR)WlCancel,
            GetModuleHandleW(nullptr), nullptr);
        dialogs.whitelistSaveBtn = CreateWindowExW(0, L"BUTTON", T(tv::i18n::Key::WhitelistSaveBtn).c_str(),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 1, 1, w, (HMENU)(INT_PTR)WlSave,
            GetModuleHandleW(nullptr), nullptr);
        SetWindowSubclass(dialogs.whitelistEnableBtn, hoverProc, 1, 0);
        SetWindowSubclass(dialogs.whitelistCancelBtn, hoverProc, 1, 0);
        SetWindowSubclass(dialogs.whitelistSaveBtn, hoverProc, 1, 0);
        layoutWhitelistControls(w, GetDpiForWindow(w));
        SetFocus(dialogs.whitelistEdit);
        return 0;
    }
    case WM_SIZE:
        layoutWhitelistControls(w, GetDpiForWindow(w));
        return 0;
    case WM_DPICHANGED: {
        auto r = reinterpret_cast<const RECT *>(b);
        SetWindowPos(w, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER);
        layoutWhitelistControls(w, HIWORD(a));
        return 0;
    }
    case WM_CTLCOLOREDIT: {
        SetBkColor((HDC)a, theme.bg);
        SetTextColor((HDC)a, theme.ink);
        return (LRESULT)theme.surfaceBrush;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        paintWhitelistDialog(w);
        return 0;
    case WM_DRAWITEM: {
        auto &di = *(DRAWITEMSTRUCT *)b;
        if (di.CtlID == WlEnable) drawWhitelistToggle(di);
        else drawWhitelistButton(di);
        return TRUE;
    }
    case WM_COMMAND: {
        int id = LOWORD(a), code = HIWORD(a);
        if (code != BN_CLICKED) break;
        if (id == WlEnable) {
            dialogs.whitelistEnabled = !dialogs.whitelistEnabled;
            InvalidateRect(dialogs.whitelistEnableBtn, nullptr, TRUE);
            UpdateWindow(dialogs.whitelistEnableBtn);
            return 0;
        }
        if (id == WlCancel) {
            DestroyWindow(w);
            return 0;
        }
        if (id == WlSave) {
            applyWhitelistFromDialog(w);
            return 0;
        }
        break;
    }
    case WM_NCHITTEST: {
        LRESULT hit = DefWindowProcW(w, msg, a, b);
        return hit == HTCLIENT ? HTCAPTION : hit;
    }
    case WM_CLOSE:
        DestroyWindow(w);
        return 0;
    case WM_DESTROY:
        if (dialogs.whitelistMonoFont) {
            DeleteObject(dialogs.whitelistMonoFont);
            dialogs.whitelistMonoFont = nullptr;
        }
        dialogs.whitelistEdit = nullptr;
        dialogs.whitelistEnableBtn = nullptr;
        dialogs.whitelistSaveBtn = nullptr;
        dialogs.whitelistCancelBtn = nullptr;
        dialogs.whitelistWindow = nullptr;
        return 0;
    }
    return DefWindowProcW(w, msg, a, b);
}

void openWhitelistDialog() {
    if (dialogs.whitelistWindow) {
        SetForegroundWindow(dialogs.whitelistWindow);
        return;
    }
    RECT r{};
    GetWindowRect(mainWindow, &r);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(MonitorFromWindow(mainWindow, MONITOR_DEFAULTTONEAREST), &mi);
    int w = std::min<int>(px(420), mi.rcWork.right - mi.rcWork.left);
    int h = std::min<int>(px(288), mi.rcWork.bottom - mi.rcWork.top);
    int x = std::clamp<int>((r.left + r.right - w) / 2, mi.rcWork.left, mi.rcWork.right - w);
    int y = std::clamp<int>((r.top + r.bottom - h) / 2, mi.rcWork.top, mi.rcWork.bottom - h);
    dialogs.whitelistWindow = CreateWindowExW(WS_EX_TOOLWINDOW, whitelistClass, L"",
        WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN, x, y, w, h, mainWindow, nullptr, GetModuleHandleW(nullptr), nullptr);
}

// --- Fixed Access Password Dialog ---

static void paintPasswordDialog(HWND w) {
    ensureD2D();
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(w, &ps);
    RECT cr{};
    GetClientRect(w, &cr);
    int cw = std::max(1L, cr.right), ch = std::max(1L, cr.bottom);
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, cw, ch);
    auto oldBmp = SelectObject(mem, bmp);

    if (theme.d2dRT) {
        RECT lr{0, 0, cw, ch};
        theme.d2dRT->BindDC(mem, &lr);
        theme.d2dRT->BeginDraw();
        theme.d2dRT->SetTransform(D2D1::Matrix3x2F::Identity());
        theme.d2dRT->Clear(d2dColor(theme.card));
        auto edgeBr = makeBrush(theme.line, theme.highContrast ? 1.0f : theme.darkMode ? 0.85f : 1.0f);
        theme.d2dRT->DrawRectangle(D2D1::RectF(0.5f, 0.5f, float(cw) - 0.5f, float(ch) - 0.5f), edgeBr.Get(), 1.0f);

        float pad = pxf(20.0f);
        drawText(T(tv::i18n::Key::PasswordTitle), theme.fmtHost.Get(), pad, pxf(14.0f),
                 float(cw) - pad * 2.0f, pxf(22.0f), theme.ink);
        auto hint = T(tv::i18n::Key::PasswordHint);
        ComPtr<IDWriteTextLayout> hintLayout;
        if (theme.fmtSmall && theme.dwFactory &&
            SUCCEEDED(theme.dwFactory->CreateTextLayout(hint.c_str(), UINT32(hint.size()), theme.fmtSmall.Get(),
                                                        float(cw) - pad * 2.0f, pxf(40.0f), &hintLayout))) {
            hintLayout->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
            hintLayout->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, pxf(15.5f), pxf(11.0f));
            auto br = makeBrush(theme.muted);
            theme.d2dRT->DrawTextLayout(D2D1::Point2F(pad, pxf(40.0f)), hintLayout.Get(), br.Get(),
                                        D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }
        if (!dialogs.passwordError.empty()) {
            drawText(dialogs.passwordError, theme.fmtSmall.Get(), pad, pxf(154.0f),
                     float(cw) - pad * 2.0f, pxf(16.0f), RGB(224, 68, 62));
        }
        theme.d2dRT->EndDraw();
    }
    BitBlt(dc, 0, 0, cw, ch, mem, 0, 0, SRCCOPY);
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(w, &ps);
}

static void drawPasswordButton(const DRAWITEMSTRUCT &d) {
    ensureD2D();
    if (!theme.d2dRT) return;
    RECT r = d.rcItem;
    int bw = std::max(1L, r.right - r.left), bh = std::max(1L, r.bottom - r.top);
    HDC mem = CreateCompatibleDC(d.hDC);
    HBITMAP bmp = CreateCompatibleBitmap(d.hDC, bw, bh);
    auto oldBmp = SelectObject(mem, bmp);
    RECT lr{0, 0, bw, bh};
    theme.d2dRT->BindDC(mem, &lr);
    theme.d2dRT->BeginDraw();
    theme.d2dRT->SetTransform(D2D1::Matrix3x2F::Identity());
    theme.d2dRT->Clear(d2dColor(theme.card));
    bool primary = (d.CtlID == PwSave);
    bool hot = (d.hwndItem == hotButton);
    bool pressed = (d.itemState & ODS_SELECTED) != 0;
    bool enabled = !(d.itemState & ODS_DISABLED);
    COLORREF fg = !enabled ? theme.muted : primary ? theme.accentText : theme.ink;
    if (primary && enabled) {
        COLORREF topC = pressed ? RGB(32, 96, 212) : hot ? RGB(48, 120, 242) : RGB(45, 117, 240);
        COLORREF botC = pressed ? RGB(40, 106, 224) : hot ? RGB(66, 138, 252) : RGB(58, 130, 246);
        fillGradientButton(0.0f, 0.0f, float(bw), float(bh), pxf(8.0f), topC, botC, pressed ? 0.08f : 0.16f);
    } else {
        COLORREF fill = !enabled ? theme.bg : pressed ? theme.tint : hot ? theme.btnHover : theme.bg;
        COLORREF edge = !enabled ? theme.line : hot ? theme.muted : theme.line;
        fillRoundRect(0.0f, 0.0f, float(bw), float(bh), pxf(8.0f), fill, edge, 1.0f, 1.0f);
    }
    drawText(getText(d.hwndItem), theme.fmtSemiBold.Get(), 0.0f, 0.0f, float(bw), float(bh), fg,
             DWRITE_TEXT_ALIGNMENT_CENTER);
    theme.d2dRT->EndDraw();
    BitBlt(d.hDC, r.left, r.top, bw, bh, mem, 0, 0, SRCCOPY);
    if ((d.itemState & ODS_FOCUS) && !(d.itemState & ODS_NOFOCUSRECT)) {
        RECT f = r;
        InflateRect(&f, -px(4), -px(4));
        DrawFocusRect(d.hDC, &f);
    }
    SelectObject(mem, oldBmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

static void layoutPasswordControls(HWND w, int s) {
    auto dpx = [s](int n) { return MulDiv(n, s * theme.textScale, 9600); };
    HFONT nextFont = CreateFontW(-dpx(13), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_NATURAL_QUALITY, DEFAULT_PITCH,
                                 L"Consolas");
    if (nextFont) SendMessageW(dialogs.passwordEdit, WM_SETFONT, (WPARAM)nextFont, TRUE);
    RECT cr{};
    GetClientRect(w, &cr);
    int cw = cr.right;
    int pad = dpx(20), btnH = dpx(30), gap = dpx(8);
    int saveW = dpx(80), cancelW = dpx(80);
    int btnY = cr.bottom - pad - btnH;
    if (dialogs.passwordEdit)
        MoveWindow(dialogs.passwordEdit, pad, dpx(88), cw - pad * 2, dpx(34), TRUE);
    if (dialogs.passwordSaveBtn)
        MoveWindow(dialogs.passwordSaveBtn, cw - pad - saveW, btnY, saveW, btnH, TRUE);
    if (dialogs.passwordCancelBtn)
        MoveWindow(dialogs.passwordCancelBtn, cw - pad - saveW - gap - cancelW, btnY, cancelW, btnH, TRUE);
    InvalidateRect(w, nullptr, TRUE);
}

static void applyPasswordFromDialog(HWND w) {
    if (dialogs.passwordSaving) return;
    std::wstring pw = getText(dialogs.passwordEdit);
    if (pw.empty()) {
        dialogs.passwordError = T(tv::i18n::Key::PasswordEmpty);
        InvalidateRect(w, nullptr, FALSE);
        return;
    }
    dialogs.passwordSaving = true;
    auto err = postPassword(tv::i18n::toUtf8(pw));
    dialogs.passwordSaving = false;
    if (err) {
        dialogs.passwordError = *err;
        InvalidateRect(w, nullptr, FALSE);
        return;
    }
    dialogs.passwordError.clear();
    DestroyWindow(w);
    render();
}

LRESULT CALLBACK passwordProc(HWND w, UINT msg, WPARAM a, LPARAM b) {
    switch (msg) {
    case WM_CREATE: {
        applyPopoverDwmStyle(w);
        dialogs.passwordError.clear();
        dialogs.passwordSaving = false;
        std::wstring current;
        if (auto pw = fetchPassword()) current = *pw;
        else dialogs.passwordError = L"Could not load password";
        dialogs.passwordEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", current.c_str(),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
            0, 0, 1, 1, w, (HMENU)(INT_PTR)PwEdit, GetModuleHandleW(nullptr), nullptr);
        dialogs.passwordCancelBtn = CreateWindowExW(0, L"BUTTON", T(tv::i18n::Key::PasswordCancelBtn).c_str(),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 1, 1, w, (HMENU)(INT_PTR)PwCancel,
            GetModuleHandleW(nullptr), nullptr);
        dialogs.passwordSaveBtn = CreateWindowExW(0, L"BUTTON", T(tv::i18n::Key::PasswordSaveBtn).c_str(),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 1, 1, w, (HMENU)(INT_PTR)PwSave,
            GetModuleHandleW(nullptr), nullptr);
        SetWindowSubclass(dialogs.passwordCancelBtn, hoverProc, 1, 0);
        SetWindowSubclass(dialogs.passwordSaveBtn, hoverProc, 1, 0);
        layoutPasswordControls(w, GetDpiForWindow(w));
        SetFocus(dialogs.passwordEdit);
        SendMessageW(dialogs.passwordEdit, EM_SETSEL, 0, -1);
        return 0;
    }
    case WM_SIZE:
        layoutPasswordControls(w, GetDpiForWindow(w));
        return 0;
    case WM_DPICHANGED: {
        auto r = reinterpret_cast<const RECT *>(b);
        SetWindowPos(w, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER);
        layoutPasswordControls(w, HIWORD(a));
        return 0;
    }
    case WM_CTLCOLOREDIT: {
        SetBkColor((HDC)a, theme.bg);
        SetTextColor((HDC)a, theme.ink);
        return (LRESULT)theme.surfaceBrush;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        paintPasswordDialog(w);
        return 0;
    case WM_DRAWITEM:
        drawPasswordButton(*(DRAWITEMSTRUCT *)b);
        return TRUE;
    case WM_COMMAND: {
        int id = LOWORD(a), code = HIWORD(a);
        if (code != BN_CLICKED) break;
        if (id == PwCancel) { DestroyWindow(w); return 0; }
        if (id == PwSave) { applyPasswordFromDialog(w); return 0; }
        break;
    }
    case WM_NCHITTEST: {
        LRESULT hit = DefWindowProcW(w, msg, a, b);
        return hit == HTCLIENT ? HTCAPTION : hit;
    }
    case WM_CLOSE:
        DestroyWindow(w);
        return 0;
    case WM_DESTROY:
        dialogs.passwordEdit = nullptr;
        dialogs.passwordSaveBtn = nullptr;
        dialogs.passwordCancelBtn = nullptr;
        dialogs.passwordWindow = nullptr;
        return 0;
    }
    return DefWindowProcW(w, msg, a, b);
}

void openPasswordDialog() {
    if (dialogs.passwordWindow) {
        SetForegroundWindow(dialogs.passwordWindow);
        return;
    }
    RECT r{};
    GetWindowRect(mainWindow, &r);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(MonitorFromWindow(mainWindow, MONITOR_DEFAULTTONEAREST), &mi);
    int w = std::min<int>(px(400), mi.rcWork.right - mi.rcWork.left);
    int h = std::min<int>(px(200), mi.rcWork.bottom - mi.rcWork.top);
    int x = std::clamp<int>((r.left + r.right - w) / 2, mi.rcWork.left, mi.rcWork.right - w);
    int y = std::clamp<int>((r.top + r.bottom - h) / 2, mi.rcWork.top, mi.rcWork.bottom - h);
    dialogs.passwordWindow = CreateWindowExW(WS_EX_TOOLWINDOW, passwordClass, L"",
        WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN, x, y, w, h, mainWindow, nullptr, GetModuleHandleW(nullptr), nullptr);
}

// --- Software Update ---

void startUpdateCheck(bool manual) {
    if (dialogs.updateCheckBusy || dialogs.updateApplyBusy ||
        model.updateState == "downloading" || model.updateState == "verifying" || model.updateState == "installing")
        return;
    dialogs.updateCheckBusy = true;
    HWND owner = mainWindow;
    std::string lang = model.language;
    std::string skipped = model.skippedUpdateVersion;
    std::thread([owner, lang, manual, skipped] {
        bool hostReachable = false;
        auto result = std::make_unique<tv::updater::CheckResult>();
        if (auto hostDoc = requestHostUpdateCheck(manual, hostReachable)) {
            auto root = hostDoc->root();
            result->ok = root.boolean("ok", false);
            result->updateAvailable = root.boolean("updateAvailable", false);
            result->currentVersion = root.str("currentVersion", tv::updater::currentVersion());
            result->error = root.str("error");
            if (auto u = root["update"]; u.isObject()) {
                result->info.version = u.str("available");
                result->info.notes = u.str("notes");
            }
        } else if (!hostReachable) {
            *result = tv::updater::checkForUpdates(lang, manual, skipped);
        } else {
            result->currentVersion = tv::updater::currentVersion();
            result->error = "Host update check failed.";
        }
        if (PostMessageW(owner, updateChecked, manual ? 1 : 0, (LPARAM)result.get()))
            result.release();
    }).detach();
}

void promptAvailableUpdate() {
    if (dialogs.updatePromptOpen || dialogs.updateApplyBusy || model.updateState != "available")
        return;
    dialogs.updatePromptOpen = true;
    const std::string verStr = model.updateAvailable.empty() && dialogs.activeUpdateInfo
                                   ? dialogs.activeUpdateInfo->version
                                   : model.updateAvailable;
    const std::string notesStr = model.updateNotes.empty() && dialogs.activeUpdateInfo
                                     ? dialogs.activeUpdateInfo->notes
                                     : model.updateNotes;
    const std::wstring appTitle = T(tv::i18n::Key::AppTitle);
    std::wstring instruction = T(tv::i18n::Key::UpdateAvailableTitle);
    if (!verStr.empty())
        instruction += L" (v" + tv::i18n::toWide(verStr) + L")";
    const std::wstring content = tv::i18n::toWide(notesStr);
    const std::wstring updateNowLabel = T(tv::i18n::Key::UpdateNowBtn);
    const std::wstring updateLaterLabel = T(tv::i18n::Key::UpdateLaterBtn);

    constexpr int kBtnUpdateNow = 1001;
    constexpr int kBtnUpdateLater = 1002;
    TASKDIALOG_BUTTON buttons[2] = {
        {kBtnUpdateNow, updateNowLabel.c_str()},
        {kBtnUpdateLater, updateLaterLabel.c_str()},
    };
    TASKDIALOGCONFIG cfg{};
    cfg.cbSize = sizeof(cfg);
    cfg.hwndParent = mainWindow;
    cfg.hInstance = GetModuleHandleW(nullptr);
    cfg.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
    cfg.pszWindowTitle = appTitle.c_str();
    cfg.pszMainIcon = MAKEINTRESOURCEW(101);
    cfg.pszMainInstruction = instruction.c_str();
    cfg.pszContent = content.empty() ? nullptr : content.c_str();
    cfg.cButtons = 2;
    cfg.pButtons = buttons;
    cfg.nDefaultButton = kBtnUpdateNow;

    int pressed = 0;
    const HRESULT hr = TaskDialogIndirect(&cfg, &pressed, nullptr, nullptr);
    dialogs.updatePromptOpen = false;
    const std::string currentVer = model.updateAvailable.empty() && dialogs.activeUpdateInfo
                                       ? dialogs.activeUpdateInfo->version
                                       : model.updateAvailable;
    if (SUCCEEDED(hr) && pressed == kBtnUpdateNow && mainWindow && IsWindow(mainWindow) &&
        model.updateState == "available" && currentVer == verStr) {
        startUpdateInstall();
    }
}

void startUpdateInstall() {
    if (dialogs.updateApplyBusy) return;
    dialogs.updateApplyBusy = true;
    model.updateState = "downloading";
    model.updateProgress = 0.0;
    render();

    HWND owner = mainWindow;
    auto fallbackInfo = dialogs.activeUpdateInfo;
    std::string lang = model.language;
    DWORD pid = GetCurrentProcessId();
    std::thread([owner, fallbackInfo, lang, pid] {
        bool hostReachable = false;
        auto started = startHostUpdateInstall(true, pid, hostReachable);
        auto result = std::make_unique<tv::updater::ApplyResult>();
        if (started) {
            bool sawInstalling = false;
            tv::updater::ApplyStage lastStage = tv::updater::ApplyStage::Downloading;
            int lastPermille = -1;
            const ULONGLONG deadline = GetTickCount64() + 10ULL * 60ULL * 1000ULL;
            while (GetTickCount64() < deadline) {
                Sleep(250);
                auto stDoc = fetchHostUpdateState();
                if (!stDoc) {
                    if (sawInstalling) {
                        result->ok = true;
                    } else {
                        result->error = "Lost connection to TailRemote host during update.";
                    }
                    break;
                }
                auto upd = stDoc->root()["update"];
                std::string phase = upd.str("state", "idle");
                if (phase == "downloading") {
                    int permille = std::clamp(int(upd.num("progress", 0.0) * 1000.0), 0, 1000);
                    if (lastStage != tv::updater::ApplyStage::Downloading || permille != lastPermille) {
                        lastStage = tv::updater::ApplyStage::Downloading;
                        lastPermille = permille;
                        PostMessageW(owner, updateStageMsg, static_cast<WPARAM>(lastStage), LPARAM(permille));
                    }
                } else if (phase == "verifying" && lastStage != tv::updater::ApplyStage::Verifying) {
                    lastStage = tv::updater::ApplyStage::Verifying;
                    PostMessageW(owner, updateStageMsg, static_cast<WPARAM>(lastStage), 1000);
                } else if (phase == "installing") {
                    sawInstalling = true;
                    if (lastStage != tv::updater::ApplyStage::Installing) {
                        lastStage = tv::updater::ApplyStage::Installing;
                        PostMessageW(owner, updateStageMsg, static_cast<WPARAM>(lastStage), 1000);
                    }
                } else if (phase == "error") {
                    result->error = upd.str("error", "Update failed.");
                    break;
                } else if (phase == "idle" || phase == "available") {
                    if (sawInstalling) {
                        result->ok = true;
                    } else {
                        result->error = "Update did not complete.";
                    }
                    break;
                }
            }
            if (!result->ok && result->error.empty()) {
                result->error = "Update timed out.";
            }
        } else if (!hostReachable) {
            std::optional<tv::updater::UpdateInfo> offlineInfo = fallbackInfo;
            if (!offlineInfo || offlineInfo->urls.empty() || offlineInfo->sha256.empty()) {
                auto refreshed = tv::updater::checkForUpdates(lang, true, "");
                if (refreshed.ok && refreshed.updateAvailable) {
                    offlineInfo = std::move(refreshed.info);
                } else {
                    result->error = refreshed.error.empty() ? "No update available." : refreshed.error;
                }
            }
            if (offlineInfo && !offlineInfo->urls.empty() && !offlineInfo->sha256.empty()) {
                *result = tv::updater::downloadAndApplyUpdate(
                    *offlineInfo, true, pid,
                    [owner](tv::updater::ApplyStage st) {
                        PostMessageW(owner, updateStageMsg, static_cast<WPARAM>(st), 0);
                    },
                    [owner](double p) {
                        int permille = std::clamp(int(p * 1000.0), 0, 1000);
                        PostMessageW(owner, updateStageMsg, static_cast<WPARAM>(tv::updater::ApplyStage::Downloading),
                                     LPARAM(permille));
                    });
            }
        } else {
            result->error = "No update available.";
        }
        if (PostMessageW(owner, updateApplied, 0, (LPARAM)result.get()))
            result.release();
    }).detach();
}

} // namespace panel_ui
