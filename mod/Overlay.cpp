#include "pch.h"
#include "Overlay.h"
#include "ApClient.h"
#include "SaveManager.h"
#include "lib/detours.h"

#include <Windows.h>
#include <windowsx.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")

namespace Overlay
{
    namespace
    {
        constexpr int kPanelW = 540;
        constexpr int kPanelH = 460;
        constexpr int kPanelX = 24;
        constexpr int kPanelY = 24;

        enum class FocusField
        {
            None,
            Server,
            Slot,
            Password,
            Chat
        };

        struct ButtonRect
        {
            RECT rc;
            const char* id;
        };

        ApClient* g_client = nullptr;
        SaveManager* g_saveMgr = nullptr;
        std::atomic<bool> g_visible{ false };
        std::atomic<bool> g_initialized{ false };
        std::mutex g_uiMutex;

        FocusField g_focus = FocusField::None;
        std::string g_editServer;
        std::string g_editSlot;
        std::string g_editPassword;
        std::string g_editChat;

        std::string g_currentRoom;
        size_t g_roomCleared = 0;
        size_t g_roomTotal = 0;
        std::deque<std::string> g_transitions;

        // DX11 hook state
        using PresentFn = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
        PresentFn g_origPresent = nullptr;
        HWND g_gameHwnd = nullptr;
        WNDPROC g_origWndProc = nullptr;

        ID3D11Device* g_device = nullptr;
        ID3D11DeviceContext* g_context = nullptr;
        ID3D11RenderTargetView* g_rtv = nullptr;
        ID3D11VertexShader* g_vs = nullptr;
        ID3D11PixelShader* g_ps = nullptr;
        ID3D11InputLayout* g_layout = nullptr;
        ID3D11Buffer* g_vb = nullptr;
        ID3D11Texture2D* g_tex = nullptr;
        ID3D11ShaderResourceView* g_srv = nullptr;
        ID3D11SamplerState* g_sampler = nullptr;
        ID3D11BlendState* g_blend = nullptr;
        ID3D11RasterizerState* g_raster = nullptr;
        ID3D11DepthStencilState* g_depth = nullptr;

        HDC g_memDC = nullptr;
        HBITMAP g_dib = nullptr;
        uint32_t* g_dibPixels = nullptr;
        HFONT g_fontTitle = nullptr;
        HFONT g_fontBody = nullptr;
        HFONT g_fontSmall = nullptr;

        RECT g_rcServer{ 18, 52, 340, 76 };
        RECT g_rcSlot{ 18, 86, 220, 110 };
        RECT g_rcPass{ 230, 86, 340, 110 };
        RECT g_rcBtnConnect{ 352, 52, 522, 76 };
        RECT g_rcBtnSolo{ 352, 86, 442, 110 };
        RECT g_rcBtnDL{ 448, 86, 522, 110 };
        RECT g_rcChat{ 18, 418, 434, 444 };
        RECT g_rcBtnSend{ 442, 418, 522, 444 };

        struct QuadVertex
        {
            float x, y, u, v;
        };

        const char* kShaderSrc = R"(
            struct VS_IN { float2 pos : POSITION; float2 uv : TEXCOORD0; };
            struct PS_IN { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; };
            Texture2D tex0 : register(t0);
            SamplerState samp0 : register(s0);
            PS_IN VSMain(VS_IN i) {
                PS_IN o;
                o.pos = float4(i.pos, 0.0, 1.0);
                o.uv = i.uv;
                return o;
            }
            float4 PSMain(PS_IN i) : SV_TARGET {
                return tex0.Sample(samp0, i.uv);
            }
        )";

        bool PtInRectLocal(const RECT& r, int x, int y)
        {
            return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
        }

        void FillRectSolid(HDC dc, const RECT& r, COLORREF color)
        {
            HBRUSH br = CreateSolidBrush(color);
            FillRect(dc, &r, br);
            DeleteObject(br);
        }

        void FrameRectSolid(HDC dc, const RECT& r, COLORREF color)
        {
            HBRUSH br = CreateSolidBrush(color);
            FrameRect(dc, &r, br);
            DeleteObject(br);
        }

        void DrawTextBox(HDC dc, const RECT& r, const char* placeholder, const std::string& val, bool focused, bool mask)
        {
            FillRectSolid(dc, r, focused ? RGB(34, 40, 56) : RGB(22, 26, 36));
            FrameRectSolid(dc, r, focused ? RGB(130, 180, 255) : RGB(70, 82, 108));
            RECT inner = { r.left + 6, r.top + 3, r.right - 6, r.bottom - 2 };
            std::string display;
            if (val.empty())
            {
                SetTextColor(dc, RGB(120, 130, 150));
                display = placeholder;
            }
            else
            {
                SetTextColor(dc, RGB(235, 240, 250));
                display = mask ? std::string(val.size(), '*') : val;
            }
            if (focused)
                display.push_back('_');
            DrawTextA(dc, display.c_str(), -1, &inner, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }

        void DrawButton(HDC dc, const RECT& r, const char* label, COLORREF bg, COLORREF fg = RGB(240, 245, 255))
        {
            FillRectSolid(dc, r, bg);
            FrameRectSolid(dc, r, RGB(110, 130, 170));
            SetTextColor(dc, fg);
            RECT inner = r;
            DrawTextA(dc, label, -1, &inner, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }

        void EnsureGdiSurface()
        {
            if (g_memDC)
                return;
            HDC screen = GetDC(nullptr);
            g_memDC = CreateCompatibleDC(screen);
            ReleaseDC(nullptr, screen);

            BITMAPINFO bmi{};
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = kPanelW;
            bmi.bmiHeader.biHeight = -kPanelH; // top-down
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;

            g_dib = CreateDIBSection(g_memDC, &bmi, DIB_RGB_COLORS, reinterpret_cast<void**>(&g_dibPixels), nullptr, 0);
            SelectObject(g_memDC, g_dib);
            SetBkMode(g_memDC, TRANSPARENT);

            g_fontTitle = CreateFontA(18, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, "Segoe UI");
            g_fontBody = CreateFontA(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, "Segoe UI");
            g_fontSmall = CreateFontA(13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH, "Consolas");
        }

        void RenderOverlayToDib()
        {
            EnsureGdiSurface();
            if (!g_dibPixels || !g_client)
                return;

            RECT full{ 0, 0, kPanelW, kPanelH };
            FillRectSolid(g_memDC, full, RGB(14, 17, 25));
            FrameRectSolid(g_memDC, full, RGB(90, 118, 168));

            // Header bar
            RECT hdr{ 1, 1, kPanelW - 1, 38 };
            FillRectSolid(g_memDC, hdr, RGB(24, 30, 44));
            SelectObject(g_memDC, g_fontTitle);
            SetTextColor(g_memDC, RGB(220, 232, 255));
            RECT titleRc{ 14, 6, 310, 34 };
            DrawTextA(g_memDC, "Ender Lilies Decrypted (F1)", -1, &titleRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

            // Status pill
            ApClient::State st = g_client->GetState();
            std::string status = g_client->GetStatusText();
            SelectObject(g_memDC, g_fontSmall);
            COLORREF stColor = RGB(180, 190, 210);
            if (st == ApClient::State::Connected || st == ApClient::State::SoloMode)
                stColor = RGB(129, 212, 140);
            else if (st == ApClient::State::Connecting)
                stColor = RGB(255, 224, 130);
            else if (st == ApClient::State::Error)
                stColor = RGB(240, 110, 110);
            SetTextColor(g_memDC, stColor);
            RECT stRc{ 312, 6, kPanelW - 12, 34 };
            DrawTextA(g_memDC, status.c_str(), -1, &stRc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

            SelectObject(g_memDC, g_fontBody);
            std::string srv, slt, pwd, cht, room;
            size_t rClr = 0, rTot = 0;
            std::vector<std::string> trans;
            FocusField focus;
            {
                std::lock_guard<std::mutex> lock(g_uiMutex);
                srv = g_editServer;
                slt = g_editSlot;
                pwd = g_editPassword;
                cht = g_editChat;
                focus = g_focus;
                room = g_currentRoom;
                rClr = g_roomCleared;
                rTot = g_roomTotal;
                trans.assign(g_transitions.begin(), g_transitions.end());
            }

            DrawTextBox(g_memDC, g_rcServer, "server:port (e.g. archipelago.gg:38281)", srv, focus == FocusField::Server, false);
            DrawTextBox(g_memDC, g_rcSlot, "Slot Name", slt, focus == FocusField::Slot, false);
            DrawTextBox(g_memDC, g_rcPass, "Password", pwd, focus == FocusField::Password, true);

            bool isConn = (st == ApClient::State::Connected || st == ApClient::State::Connecting);
            DrawButton(g_memDC, g_rcBtnConnect, isConn ? "Disconnect" : "Connect",
                isConn ? RGB(130, 48, 56) : RGB(46, 102, 168));
            DrawButton(g_memDC, g_rcBtnSolo, "Play Solo", RGB(52, 86, 72));
            DrawButton(g_memDC, g_rcBtnDL, g_client->deathLinkEnabled ? "DL: ON" : "DL: OFF",
                g_client->deathLinkEnabled ? RGB(145, 58, 58) : RGB(50, 56, 72));

            // Stats bar
            RECT statsRc{ 18, 118, kPanelW - 18, 140 };
            FillRectSolid(g_memDC, statsRc, RGB(20, 25, 36));
            SelectObject(g_memDC, g_fontSmall);
            SetTextColor(g_memDC, RGB(180, 200, 230));
            std::string statsText = "Checks: " + std::to_string(g_client->GetChecksSentCount()) + "/" +
                std::to_string(g_client->GetTotalChecksCount()) +
                " | Recv: " + std::to_string(g_client->GetReceivedItemCount());
            if (!room.empty())
                statsText += " | Room: " + room + " (" + std::to_string(rClr) + "/" + std::to_string(rTot) + ")";
            if (g_saveMgr && g_saveMgr->IsProfileActive())
                statsText += " | Save: Isolated";
            RECT statsInner{ statsRc.left + 6, statsRc.top, statsRc.right - 6, statsRc.bottom };
            DrawTextA(g_memDC, statsText.c_str(), -1, &statsInner, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

            // Feed box
            RECT feedRc{ 18, 148, kPanelW - 18, 358 };
            FillRectSolid(g_memDC, feedRc, RGB(10, 12, 18));
            FrameRectSolid(g_memDC, feedRc, RGB(52, 62, 84));
            auto msgs = g_client->GetRecentMessages(12);
            int y = feedRc.top + 6;
            for (const auto& m : msgs)
            {
                uint8_t r = static_cast<uint8_t>((m.rgba >> 24) & 0xFF);
                uint8_t g = static_cast<uint8_t>((m.rgba >> 16) & 0xFF);
                uint8_t b = static_cast<uint8_t>((m.rgba >> 8) & 0xFF);
                SetTextColor(g_memDC, RGB(r, g, b));
                RECT lineRc{ feedRc.left + 8, y, feedRc.right - 8, y + 16 };
                DrawTextA(g_memDC, m.text.c_str(), -1, &lineRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                y += 17;
            }

            // Recent transitions / ER log
            RECT erRc{ 18, 364, kPanelW - 18, 410 };
            FillRectSolid(g_memDC, erRc, RGB(16, 20, 30));
            FrameRectSolid(g_memDC, erRc, RGB(46, 56, 76));
            SetTextColor(g_memDC, RGB(150, 175, 210));
            std::string erLine = "Recent transitions: ";
            if (trans.empty())
                erLine += "(none yet)";
            else
            {
                for (size_t i = 0; i < trans.size() && i < 2; ++i)
                {
                    if (i > 0) erLine += "  |  ";
                    erLine += trans[trans.size() - 1 - i];
                }
            }
            RECT erInner{ erRc.left + 8, erRc.top + 4, erRc.right - 8, erRc.bottom - 4 };
            DrawTextA(g_memDC, erLine.c_str(), -1, &erInner, DT_LEFT | DT_VCENTER | DT_WORDBREAK);

            // Chat / !hint bar
            SelectObject(g_memDC, g_fontBody);
            DrawTextBox(g_memDC, g_rcChat, "Chat or !hint <item> (Enter to send)", cht, focus == FocusField::Chat, false);
            DrawButton(g_memDC, g_rcBtnSend, "Send", RGB(52, 86, 138));

            // Set alpha channel to 235 (opaque enough to read cleanly, subtle translucency)
            // Note: GDI writes BGRA with A=0; convert BGRA -> RGBA and set A=235.
            const size_t total = static_cast<size_t>(kPanelW) * kPanelH;
            for (size_t i = 0; i < total; ++i)
            {
                uint32_t bgra = g_dibPixels[i];
                uint32_t b = (bgra & 0xFF);
                uint32_t g = ((bgra >> 8) & 0xFF);
                uint32_t r = ((bgra >> 16) & 0xFF);
                g_dibPixels[i] = (235u << 24) | (b << 16) | (g << 8) | r;
            }
        }

        void SendCurrentChat()
        {
            std::string msg;
            {
                std::lock_guard<std::mutex> lock(g_uiMutex);
                msg = g_editChat;
                g_editChat.clear();
            }
            if (!msg.empty() && g_client)
                g_client->SendChat(msg);
        }

        LRESULT CALLBACK HookedWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
        {
            if (msg == WM_KEYDOWN && (wParam == VK_F1 || wParam == VK_INSERT))
            {
                bool next = !g_visible.load();
                g_visible.store(next);
                if (!next)
                {
                    std::lock_guard<std::mutex> lock(g_uiMutex);
                    g_focus = FocusField::None;
                }
                return 0;
            }

            if (g_visible.load())
            {
                if (msg == WM_LBUTTONDOWN)
                {
                    int mx = GET_X_LPARAM(lParam) - kPanelX;
                    int my = GET_Y_LPARAM(lParam) - kPanelY;
                    if (mx >= 0 && mx < kPanelW && my >= 0 && my < kPanelH)
                    {
                        if (PtInRectLocal(g_rcServer, mx, my))
                        {
                            std::lock_guard<std::mutex> lock(g_uiMutex);
                            g_focus = FocusField::Server;
                        }
                        else if (PtInRectLocal(g_rcSlot, mx, my))
                        {
                            std::lock_guard<std::mutex> lock(g_uiMutex);
                            g_focus = FocusField::Slot;
                        }
                        else if (PtInRectLocal(g_rcPass, mx, my))
                        {
                            std::lock_guard<std::mutex> lock(g_uiMutex);
                            g_focus = FocusField::Password;
                        }
                        else if (PtInRectLocal(g_rcChat, mx, my))
                        {
                            std::lock_guard<std::mutex> lock(g_uiMutex);
                            g_focus = FocusField::Chat;
                        }
                        else if (PtInRectLocal(g_rcBtnConnect, mx, my) && g_client)
                        {
                            auto st = g_client->GetState();
                            if (st == ApClient::State::Connected || st == ApClient::State::Connecting)
                                g_client->Disconnect();
                            else
                            {
                                std::string s, sl, p;
                                {
                                    std::lock_guard<std::mutex> lock(g_uiMutex);
                                    s = g_editServer;
                                    sl = g_editSlot;
                                    p = g_editPassword;
                                }
                                g_client->Connect(s, sl, p, g_client->deathLinkEnabled);
                            }
                        }
                        else if (PtInRectLocal(g_rcBtnSolo, mx, my) && g_client)
                        {
                            g_client->StartSoloFromFile();
                        }
                        else if (PtInRectLocal(g_rcBtnDL, mx, my) && g_client)
                        {
                            g_client->SetDeathLinkEnabled(!g_client->deathLinkEnabled);
                        }
                        else if (PtInRectLocal(g_rcBtnSend, mx, my))
                        {
                            SendCurrentChat();
                        }
                        return 0;
                    }
                }
                else if (msg == WM_CHAR)
                {
                    FocusField f;
                    {
                        std::lock_guard<std::mutex> lock(g_uiMutex);
                        f = g_focus;
                    }
                    if (f != FocusField::None)
                    {
                        char ch = static_cast<char>(wParam);
                        if (ch == '\r')
                        {
                            if (f == FocusField::Chat)
                                SendCurrentChat();
                            return 0;
                        }
                        std::lock_guard<std::mutex> lock(g_uiMutex);
                        std::string* target = nullptr;
                        if (f == FocusField::Server) target = &g_editServer;
                        else if (f == FocusField::Slot) target = &g_editSlot;
                        else if (f == FocusField::Password) target = &g_editPassword;
                        else if (f == FocusField::Chat) target = &g_editChat;
                        if (target)
                        {
                            if (ch == '\b')
                            {
                                if (!target->empty()) target->pop_back();
                            }
                            else if (ch >= 32 && ch < 127 && target->size() < 120)
                            {
                                target->push_back(ch);
                            }
                        }
                        return 0;
                    }
                }
            }

            return CallWindowProcA(g_origWndProc, hwnd, msg, wParam, lParam);
        }

        bool InitD3DResources(IDXGISwapChain* swapChain)
        {
            if (g_device)
                return true;

            if (FAILED(swapChain->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&g_device))))
                return false;
            g_device->GetImmediateContext(&g_context);

            DXGI_SWAP_CHAIN_DESC desc{};
            swapChain->GetDesc(&desc);
            g_gameHwnd = desc.OutputWindow;
            if (g_gameHwnd && !g_origWndProc)
            {
                g_origWndProc = reinterpret_cast<WNDPROC>(
                    SetWindowLongPtrA(g_gameHwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(HookedWndProc)));
            }

            ID3DBlob* vsBlob = nullptr;
            ID3DBlob* psBlob = nullptr;
            if (FAILED(D3DCompile(kShaderSrc, std::strlen(kShaderSrc), nullptr, nullptr, nullptr, "VSMain", "vs_4_0", 0, 0, &vsBlob, nullptr)))
                return false;
            if (FAILED(D3DCompile(kShaderSrc, std::strlen(kShaderSrc), nullptr, nullptr, nullptr, "PSMain", "ps_4_0", 0, 0, &psBlob, nullptr)))
            {
                vsBlob->Release();
                return false;
            }

            g_device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &g_vs);
            g_device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &g_ps);

            D3D11_INPUT_ELEMENT_DESC ied[] = {
                { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
                { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            };
            g_device->CreateInputLayout(ied, 2, vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), &g_layout);
            vsBlob->Release();
            psBlob->Release();

            D3D11_BUFFER_DESC bd{};
            bd.ByteWidth = sizeof(QuadVertex) * 6;
            bd.Usage = D3D11_USAGE_DYNAMIC;
            bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            g_device->CreateBuffer(&bd, nullptr, &g_vb);

            D3D11_TEXTURE2D_DESC td{};
            td.Width = kPanelW;
            td.Height = kPanelH;
            td.MipLevels = 1;
            td.ArraySize = 1;
            td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            td.SampleDesc.Count = 1;
            td.Usage = D3D11_USAGE_DYNAMIC;
            td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            td.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            g_device->CreateTexture2D(&td, nullptr, &g_tex);
            if (g_tex)
                g_device->CreateShaderResourceView(g_tex, nullptr, &g_srv);

            D3D11_SAMPLER_DESC sd{};
            sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
            sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
            g_device->CreateSamplerState(&sd, &g_sampler);

            D3D11_BLEND_DESC bld{};
            bld.RenderTarget[0].BlendEnable = TRUE;
            bld.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
            bld.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
            bld.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
            bld.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
            bld.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
            bld.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
            bld.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
            g_device->CreateBlendState(&bld, &g_blend);

            D3D11_RASTERIZER_DESC rd{};
            rd.FillMode = D3D11_FILL_SOLID;
            rd.CullMode = D3D11_CULL_NONE;
            g_device->CreateRasterizerState(&rd, &g_raster);

            D3D11_DEPTH_STENCIL_DESC dsd{};
            dsd.DepthEnable = FALSE;
            g_device->CreateDepthStencilState(&dsd, &g_depth);

            return true;
        }

        HRESULT STDMETHODCALLTYPE HookedPresent(IDXGISwapChain* swapChain, UINT syncInterval, UINT flags)
        {
            if (InitD3DResources(swapChain) && g_visible.load() && g_tex && g_vb && g_vs && g_ps)
            {
                ID3D11Texture2D* backBuf = nullptr;
                if (SUCCEEDED(swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&backBuf))) && backBuf)
                {
                    D3D11_TEXTURE2D_DESC bbDesc{};
                    backBuf->GetDesc(&bbDesc);
                    ID3D11RenderTargetView* rtv = nullptr;
                    if (SUCCEEDED(g_device->CreateRenderTargetView(backBuf, nullptr, &rtv)) && rtv)
                    {
                        RenderOverlayToDib();

                        D3D11_MAPPED_SUBRESOURCE mapped{};
                        if (SUCCEEDED(g_context->Map(g_tex, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
                        {
                            for (int row = 0; row < kPanelH; ++row)
                            {
                                std::memcpy(
                                    static_cast<uint8_t*>(mapped.pData) + row * mapped.RowPitch,
                                    g_dibPixels + row * kPanelW,
                                    kPanelW * sizeof(uint32_t));
                            }
                            g_context->Unmap(g_tex, 0);
                        }

                        float W = static_cast<float>(bbDesc.Width);
                        float H = static_cast<float>(bbDesc.Height);
                        float x0 = (kPanelX / W) * 2.0f - 1.0f;
                        float y0 = 1.0f - (kPanelY / H) * 2.0f;
                        float x1 = ((kPanelX + kPanelW) / W) * 2.0f - 1.0f;
                        float y1 = 1.0f - ((kPanelY + kPanelH) / H) * 2.0f;

                        QuadVertex verts[6] = {
                            { x0, y0, 0.0f, 0.0f }, { x1, y0, 1.0f, 0.0f }, { x0, y1, 0.0f, 1.0f },
                            { x1, y0, 1.0f, 0.0f }, { x1, y1, 1.0f, 1.0f }, { x0, y1, 0.0f, 1.0f },
                        };
                        if (SUCCEEDED(g_context->Map(g_vb, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
                        {
                            std::memcpy(mapped.pData, verts, sizeof(verts));
                            g_context->Unmap(g_vb, 0);
                        }

                        D3D11_VIEWPORT vp{ 0.0f, 0.0f, W, H, 0.0f, 1.0f };
                        g_context->RSSetViewports(1, &vp);
                        g_context->OMSetRenderTargets(1, &rtv, nullptr);
                        float blendFactor[4] = { 0, 0, 0, 0 };
                        g_context->OMSetBlendState(g_blend, blendFactor, 0xFFFFFFFF);
                        g_context->OMSetDepthStencilState(g_depth, 0);
                        g_context->RSSetState(g_raster);

                        UINT stride = sizeof(QuadVertex), offset = 0;
                        g_context->IASetInputLayout(g_layout);
                        g_context->IASetVertexBuffers(0, 1, &g_vb, &stride, &offset);
                        g_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                        g_context->VSSetShader(g_vs, nullptr, 0);
                        g_context->PSSetShader(g_ps, nullptr, 0);
                        g_context->PSSetShaderResources(0, 1, &g_srv);
                        g_context->PSSetSamplers(0, 1, &g_sampler);
                        g_context->Draw(6, 0);

                        rtv->Release();
                    }
                    backBuf->Release();
                }
            }
            return g_origPresent(swapChain, syncInterval, flags);
        }

        void HookDX11Present()
        {
            WNDCLASSEXA wc{};
            wc.cbSize = sizeof(wc);
            wc.style = CS_CLASSDC;
            wc.lpfnWndProc = DefWindowProcA;
            wc.hInstance = GetModuleHandleA(nullptr);
            wc.lpszClassName = "ELDecryptedDummyDX11";
            RegisterClassExA(&wc);
            HWND dummyHwnd = CreateWindowA(wc.lpszClassName, "", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, nullptr, nullptr, wc.hInstance, nullptr);
            if (!dummyHwnd)
                return;

            DXGI_SWAP_CHAIN_DESC sd{};
            sd.BufferCount = 1;
            sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            sd.OutputWindow = dummyHwnd;
            sd.SampleDesc.Count = 1;
            sd.Windowed = TRUE;
            sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

            IDXGISwapChain* dummySwap = nullptr;
            ID3D11Device* dummyDev = nullptr;
            ID3D11DeviceContext* dummyCtx = nullptr;
            D3D_FEATURE_LEVEL fl{};

            if (SUCCEEDED(D3D11CreateDeviceAndSwapChain(
                nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
                &sd, &dummySwap, &dummyDev, &fl, &dummyCtx)))
            {
                void** vtable = *reinterpret_cast<void***>(dummySwap);
                g_origPresent = reinterpret_cast<PresentFn>(vtable[8]);

                DetourTransactionBegin();
                DetourUpdateThread(GetCurrentThread());
                DetourAttach(reinterpret_cast<PVOID*>(&g_origPresent), HookedPresent);
                DetourTransactionCommit();

                dummySwap->Release();
                dummyDev->Release();
                dummyCtx->Release();
            }

            DestroyWindow(dummyHwnd);
            UnregisterClassA(wc.lpszClassName, wc.hInstance);
        }
    }

    void Initialize(ApClient* client, SaveManager* saveManager)
    {
        if (g_initialized.exchange(true))
            return;

        g_client = client;
        g_saveMgr = saveManager;
        if (g_client)
        {
            std::lock_guard<std::mutex> lock(g_uiMutex);
            g_editServer = g_client->server;
            g_editSlot = g_client->slotName;
            g_editPassword = g_client->password;
        }
        HookDX11Present();
    }

    void Shutdown()
    {
        if (!g_initialized.exchange(false))
            return;

        if (g_gameHwnd && g_origWndProc)
        {
            SetWindowLongPtrA(g_gameHwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_origWndProc));
            g_origWndProc = nullptr;
        }
        if (g_origPresent)
        {
            DetourTransactionBegin();
            DetourUpdateThread(GetCurrentThread());
            DetourDetach(reinterpret_cast<PVOID*>(&g_origPresent), HookedPresent);
            DetourTransactionCommit();
            g_origPresent = nullptr;
        }
    }

    bool IsVisible() { return g_visible.load(); }
    void SetVisible(bool visible) { g_visible.store(visible); }

    void RecordTransition(const std::string& fromRoom, const std::string& toRoom)
    {
        std::lock_guard<std::mutex> lock(g_uiMutex);
        g_transitions.push_back(fromRoom + " -> " + toRoom);
        while (g_transitions.size() > 16)
            g_transitions.pop_front();
    }

    void UpdateRoomProgress(const std::string& roomName, size_t clearedInRoom, size_t totalInRoom)
    {
        std::lock_guard<std::mutex> lock(g_uiMutex);
        g_currentRoom = roomName;
        g_roomCleared = clearedInRoom;
        g_roomTotal = totalInRoom;
    }
}
