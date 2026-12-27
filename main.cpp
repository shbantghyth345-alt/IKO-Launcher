#define UNICODE
#define _UNICODE
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <filesystem>
#include <string>
#include <vector>
#include <cwctype>
#include <system_error>

namespace fs = std::filesystem;

// IKO Launcher - modern Win32 UI prototype.
// Microsoft authentication and full Minecraft launch are intentionally reported
// as not configured until their real authentication/launch flows are implemented.

enum : int { ID_USER=101, ID_VERSION=102, ID_LAUNCH=103, ID_MICROSOFT=104,
             ID_MODS=105, ID_ADD=106, ID_TOGGLE=107, ID_REMOVE=108, ID_FOLDER=109 };

static HWND g_user=nullptr, g_version=nullptr, g_status=nullptr, g_mods=nullptr;
static HFONT g_font=nullptr, g_fontSmall=nullptr, g_fontTitle=nullptr;
static HBRUSH g_bgBrush=nullptr, g_inputBrush=nullptr, g_listBrush=nullptr;
static const COLORREF BG=RGB(15,18,28), SIDEBAR=RGB(19,23,35), PANEL=RGB(26,32,47),
                      PANEL2=RGB(31,38,55), TEXT=RGB(239,242,250), MUTED=RGB(157,168,190),
                      ACCENT=RGB(139,92,246), ACCENT_HOVER=RGB(159,119,255),
                      GREEN=RGB(34,197,144), RED=RGB(239,95,115), INPUT=RGB(20,25,38);
static const wchar_t* VERSIONS[] = {L"1.21.8",L"1.21.11",L"26.1.2",L"26.2",L"26.3",L"26.4"};

static std::wstring rootDir(){ wchar_t p[MAX_PATH]{}; GetModuleFileNameW(nullptr,p,MAX_PATH); return fs::path(p).parent_path().wstring(); }
static std::wstring selectedVersion(){ int i=(int)SendMessageW(g_version,CB_GETCURSEL,0,0); return (i>=0&&i<6)?VERSIONS[i]:VERSIONS[0]; }
static fs::path modsDir(){ return fs::path(rootDir())/L"mods"/selectedVersion(); }
static fs::path disabledDir(){ return modsDir()/L"disabled"; }
static void setStatus(const std::wstring& s){ if(g_status) SetWindowTextW(g_status,s.c_str()); }

static void refreshMods(){
    if(!g_mods) return;
    SendMessageW(g_mods,LB_RESETCONTENT,0,0);
    std::error_code ec; fs::create_directories(modsDir(),ec); fs::create_directories(disabledDir(),ec);
    for(auto const& e:fs::directory_iterator(modsDir(),ec)){
        if(ec) break; if(!e.is_regular_file()||e.path().extension()!=L".jar") continue;
        std::wstring item=L"●  مفعّل     "+e.path().filename().wstring(); SendMessageW(g_mods,LB_ADDSTRING,0,(LPARAM)item.c_str());
    }
    ec.clear();
    for(auto const& e:fs::directory_iterator(disabledDir(),ec)){
        if(ec) break; if(!e.is_regular_file()||e.path().extension()!=L".jar") continue;
        std::wstring item=L"○  معطّل     "+e.path().filename().wstring(); SendMessageW(g_mods,LB_ADDSTRING,0,(LPARAM)item.c_str());
    }
    if(SendMessageW(g_mods,LB_GETCOUNT,0,0)==0) SendMessageW(g_mods,LB_ADDSTRING,0,(LPARAM)L"لا توجد مودات بعد — أضف ملفات JAR من جهازك.");
}
static std::wstring selectedModName(){
    int i=(int)SendMessageW(g_mods,LB_GETCURSEL,0,0); if(i==LB_ERR)return L"";
    wchar_t b[1024]{}; SendMessageW(g_mods,LB_GETTEXT,i,(LPARAM)b); std::wstring s=b;
    if(s.rfind(L"●  مفعّل     ",0)==0) return s.substr(13);
    if(s.rfind(L"○  معطّل     ",0)==0) return s.substr(13);
    return L"";
}
static bool selectedDisabled(){
    int i=(int)SendMessageW(g_mods,LB_GETCURSEL,0,0); if(i==LB_ERR)return false;
    wchar_t b[1024]{}; SendMessageW(g_mods,LB_GETTEXT,i,(LPARAM)b); return std::wstring(b).rfind(L"○  معطّل",0)==0;
}
static void addMod(){
    wchar_t file[MAX_PATH]{}; OPENFILENAMEW ofn{}; ofn.lStructSize=sizeof(ofn); ofn.hwndOwner=GetActiveWindow();
    ofn.lpstrFilter=L"Minecraft mods (*.jar)\0*.jar\0All files (*.*)\0*.*\0"; ofn.lpstrFile=file; ofn.nMaxFile=MAX_PATH;
    ofn.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST; ofn.lpstrTitle=L"اختر مود Minecraft بصيغة JAR";
    if(!GetOpenFileNameW(&ofn))return;
    try{ fs::create_directories(modsDir()); fs::path dest=modsDir()/fs::path(file).filename();
        if(fs::exists(dest)){setStatus(L"يوجد مود بهذا الاسم مسبقاً.");return;}
        fs::copy_file(file,dest); refreshMods(); setStatus(L"تمت إضافة المود. تأكد من توافقه مع إصدار اللعبة والمحمل.");
    }catch(...){setStatus(L"تعذرت إضافة المود. تحقق من صلاحيات المجلد.");}
}
static void toggleMod(){
    auto name=selectedModName(); if(name.empty()){setStatus(L"اختر موداً من القائمة أولاً.");return;}
    try{fs::path from=selectedDisabled()?disabledDir()/name:modsDir()/name; fs::path to=selectedDisabled()?modsDir()/name:disabledDir()/name;
        if(fs::exists(to)){setStatus(L"يوجد ملف بالاسم نفسه في المجلد الآخر.");return;} fs::rename(from,to); refreshMods(); setStatus(L"تم تحديث حالة المود.");
    }catch(...){setStatus(L"تعذر تغيير حالة المود.");}
}
static void removeMod(){
    auto name=selectedModName(); if(name.empty()){setStatus(L"اختر موداً من القائمة أولاً.");return;}
    fs::path p=selectedDisabled()?disabledDir()/name:modsDir()/name;
    if(MessageBoxW(GetActiveWindow(),(L"هل تريد حذف هذا المود؟\n"+name).c_str(),L"تأكيد الحذف",MB_YESNO|MB_ICONQUESTION)!=IDYES)return;
    std::error_code ec; fs::remove(p,ec); refreshMods(); setStatus(ec?L"تعذر حذف المود.":L"تم حذف المود.");
}
static void openModsFolder(){std::error_code ec;fs::create_directories(modsDir(),ec);ShellExecuteW(nullptr,L"open",modsDir().c_str(),nullptr,nullptr,SW_SHOWNORMAL);}
static void launchOffline(){
    wchar_t name[128]{}; GetWindowTextW(g_user,name,127); std::wstring username=name;
    if(username.empty()){setStatus(L"اكتب اسم اللاعب أولاً.");return;}
    for(wchar_t c:username) if(!(iswalnum(c)||c==L'_')){setStatus(L"اسم اللاعب: أحرف إنجليزية وأرقام وشرطة سفلية فقط.");return;}
    fs::path jar=fs::path(rootDir())/L"versions"/selectedVersion()/(selectedVersion()+L".jar");
    if(!fs::exists(jar)){setStatus(L"ملف اللعبة غير موجود في مجلد versions. هذه النسخة لا تثبّت اللعبة تلقائياً بعد.");return;}
    setStatus(L"ملف الإصدار موجود، لكن تشغيل Minecraft يحتاج ملفات المكتبات وAssets وبيانات الإصدار وأمر التشغيل. لم يكتمل المشغّل بعد.");
}
static void microsoftLogin(){
    MessageBoxW(GetActiveWindow(),L"تسجيل Microsoft لم يُربط بعد. يتطلب إعداد تطبيق OAuth وتنفيذ مصادقة Microsoft وXbox وMinecraft الرسمية. لن نطلب كلمة مرورك داخل IKO.",L"حساب Microsoft",MB_OK|MB_ICONINFORMATION);
}
static void drawRound(HDC dc,RECT r,int radius,COLORREF color){HBRUSH b=CreateSolidBrush(color);HPEN p=CreatePen(PS_SOLID,1,color);auto ob=SelectObject(dc,b);auto op=SelectObject(dc,p);RoundRect(dc,r.left,r.top,r.right,r.bottom,radius,radius);SelectObject(dc,ob);SelectObject(dc,op);DeleteObject(b);DeleteObject(p);}
static void drawText(HDC dc,const wchar_t* t,RECT r,COLORREF c,HFONT f,UINT flags=DT_LEFT|DT_VCENTER|DT_SINGLELINE){SetTextColor(dc,c);SetBkMode(dc,TRANSPARENT);auto old=SelectObject(dc,f);DrawTextW(dc,t,-1,&r,flags);SelectObject(dc,old);}
static void paintWindow(HWND w){
    PAINTSTRUCT ps{};HDC dc=BeginPaint(w,&ps);RECT cr{};GetClientRect(w,&cr);HBRUSH bg=CreateSolidBrush(BG);FillRect(dc,&cr,bg);DeleteObject(bg);
    RECT side{0,0,218,cr.bottom};HBRUSH sb=CreateSolidBrush(SIDEBAR);FillRect(dc,&side,sb);DeleteObject(sb);
    // Brand block
    RECT logo{24,24,62,62};drawRound(dc,logo,12,ACCENT);drawText(dc,L"IKO",logo,RGB(255,255,255),g_fontTitle,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    RECT brand{76,23,198,47};drawText(dc,L"IKO LAUNCHER",brand,TEXT,g_font,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
    RECT sub{76,45,198,65};drawText(dc,L"MINECRAFT",sub,MUTED,g_fontSmall);
    RECT nav{24,112,194,150};drawRound(dc,nav,9,PANEL2);drawText(dc,L"◈   المشغّل",{42,112,190,150},TEXT,g_font);
    drawText(dc,L"مكتبة اللعبة",{42,174,190,204},MUTED,g_fontSmall);
    drawText(dc,L"المودات",{42,214,190,244},MUTED,g_fontSmall);
    drawText(dc,L"الإعدادات",{42,254,190,284},MUTED,g_fontSmall);
    drawText(dc,L"نسخة تجريبية",{24,cr.bottom-58,194,cr.bottom-30},MUTED,g_fontSmall);
    // Main header
    drawText(dc,L"مرحباً بك في IKO",{252,25,930,68},TEXT,g_fontTitle,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
    drawText(dc,L"كل عوالم Minecraft في مكان واحد.",{252,69,930,96},MUTED,g_font,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
    // Cards
    drawRound(dc,{246,118,950,365},18,PANEL);
    drawText(dc,L"ابدأ اللعب",{275,137,920,174},TEXT,g_fontTitle,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
    drawText(dc,L"اختر حسابك وإصدار اللعبة قبل التشغيل",{275,174,920,199},MUTED,g_fontSmall,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
    drawRound(dc,{246,388,950,650},18,PANEL);
    drawText(dc,L"إدارة المودات",{275,405,920,442},TEXT,g_fontTitle,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
    drawText(dc,L"أضف ملفات JAR وفعّلها أو عطّلها للإصدار المحدد",{275,441,920,465},MUTED,g_fontSmall,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
    EndPaint(w,&ps);
}
static HWND makeLabel(HWND w,const wchar_t* t,int x,int y,int width,int height){HWND h=CreateWindowW(L"STATIC",t,WS_CHILD|WS_VISIBLE|SS_RIGHT,x,y,width,height,w,nullptr,nullptr,nullptr);SendMessageW(h,WM_SETFONT,(WPARAM)g_fontSmall,TRUE);return h;}
static HWND makeButton(HWND w,const wchar_t* t,int id,int x,int y,int width,int height){HWND h=CreateWindowW(L"BUTTON",t,WS_CHILD|WS_VISIBLE|BS_OWNERDRAW,x,y,width,height,w,(HMENU)(INT_PTR)id,nullptr,nullptr);return h;}
static void createControls(HWND w){
    g_font=CreateFontW(18,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_DONTCARE,L"Segoe UI");
    g_fontSmall=CreateFontW(15,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_DONTCARE,L"Segoe UI");
    g_fontTitle=CreateFontW(25,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_DONTCARE,L"Segoe UI");
    g_bgBrush=CreateSolidBrush(BG);g_inputBrush=CreateSolidBrush(INPUT);g_listBrush=CreateSolidBrush(PANEL2);
    makeLabel(w,L"اسم اللاعب — وضع Offline",690,211,225,22);
    g_user=CreateWindowExW(0,L"EDIT",L"Player",WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL|ES_RIGHT,660,237,260,36,w,(HMENU)ID_USER,nullptr,nullptr);SendMessageW(g_user,WM_SETFONT,(WPARAM)g_font,TRUE);
    makeLabel(w,L"إصدار Minecraft",360,211,250,22);
    g_version=CreateWindowW(WC_COMBOBOXW,L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST|WS_VSCROLL,360,237,250,180,w,(HMENU)ID_VERSION,nullptr,nullptr);
    for(auto v:VERSIONS)SendMessageW(g_version,CB_ADDSTRING,0,(LPARAM)v);SendMessageW(g_version,CB_SETCURSEL,0,0);SendMessageW(g_version,WM_SETFONT,(WPARAM)g_font,TRUE);
    makeButton(w,L"▶   تشغيل Offline",ID_LAUNCH,660,292,260,43);
    makeButton(w,L"تسجيل الدخول باستخدام Microsoft",ID_MICROSOFT,360,292,280,43);
    makeLabel(w,L"تنبيه: تشغيل اللعبة وتسجيل Microsoft يحتاجان استكمال الإعدادات والخدمات الرسمية.",310,340,610,18);
    g_mods=CreateWindowExW(0,L"LISTBOX",L"",WS_CHILD|WS_VISIBLE|LBS_NOTIFY|WS_VSCROLL|LBS_NOINTEGRALHEIGHT,275,478,640,105,w,(HMENU)ID_MODS,nullptr,nullptr);SendMessageW(g_mods,WM_SETFONT,(WPARAM)g_fontSmall,TRUE);
    makeButton(w,L"＋ إضافة مود",ID_ADD,275,594,150,36);
    makeButton(w,L"تفعيل / تعطيل",ID_TOGGLE,435,594,150,36);
    makeButton(w,L"حذف",ID_REMOVE,595,594,110,36);
    makeButton(w,L"فتح المجلد",ID_FOLDER,715,594,200,36);
    g_status=CreateWindowW(L"STATIC",L"جاهز — اختر الإصدار وأضف موداتك.",WS_CHILD|WS_VISIBLE|SS_RIGHT,252,660,700,25,w,nullptr,nullptr,nullptr);SendMessageW(g_status,WM_SETFONT,(WPARAM)g_fontSmall,TRUE);
    refreshMods();
}
static LRESULT CALLBACK WndProc(HWND w,UINT m,WPARAM a,LPARAM b){
    switch(m){
    case WM_CREATE:createControls(w);return 0;
    case WM_PAINT:paintWindow(w);return 0;
    case WM_ERASEBKGND:return 1;
    case WM_CTLCOLORSTATIC:{HDC dc=(HDC)a;SetTextColor(dc,MUTED);SetBkMode(dc,TRANSPARENT);return (LRESULT)g_bgBrush;}
    case WM_CTLCOLOREDIT:{HDC dc=(HDC)a;SetTextColor(dc,TEXT);SetBkColor(dc,INPUT);return (LRESULT)g_inputBrush;}
    case WM_CTLCOLORLISTBOX:{HDC dc=(HDC)a;SetTextColor(dc,TEXT);SetBkColor(dc,PANEL2);return (LRESULT)g_listBrush;}
    case WM_DRAWITEM:{auto dis=(DRAWITEMSTRUCT*)b;if(dis->CtlType==ODT_BUTTON){bool primary=dis->CtlID==ID_LAUNCH;bool ms=dis->CtlID==ID_MICROSOFT;COLORREF c=primary?ACCENT:(ms?PANEL2:PANEL2);if(dis->itemState&ODS_SELECTED)c=primary?ACCENT_HOVER:RGB(47,56,77);drawRound(dis->hDC,dis->rcItem,9,c);SetBkMode(dis->hDC,TRANSPARENT);SetTextColor(dis->hDC,TEXT);auto old=SelectObject(dis->hDC,g_font);wchar_t text[128]{};GetWindowTextW(dis->hwndItem,text,128);DrawTextW(dis->hDC,text,-1,(RECT*)&dis->rcItem,DT_CENTER|DT_VCENTER|DT_SINGLELINE);SelectObject(dis->hDC,old);return TRUE;}break;}
    case WM_COMMAND:switch(LOWORD(a)){case ID_LAUNCH:launchOffline();break;case ID_MICROSOFT:microsoftLogin();break;case ID_ADD:addMod();break;case ID_TOGGLE:toggleMod();break;case ID_REMOVE:removeMod();break;case ID_FOLDER:openModsFolder();break;case ID_VERSION:if(HIWORD(a)==CBN_SELCHANGE)refreshMods();break;}return 0;
    case WM_DESTROY:if(g_font)DeleteObject(g_font);if(g_fontSmall)DeleteObject(g_fontSmall);if(g_fontTitle)DeleteObject(g_fontTitle);if(g_bgBrush)DeleteObject(g_bgBrush);if(g_inputBrush)DeleteObject(g_inputBrush);if(g_listBrush)DeleteObject(g_listBrush);PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(w,m,a,b);
}
int WINAPI wWinMain(HINSTANCE h,HINSTANCE,PWSTR,int show){
    SetProcessDPIAware();INITCOMMONCONTROLSEX ic{sizeof(ic),ICC_STANDARD_CLASSES};InitCommonControlsEx(&ic);
    WNDCLASSW wc{};wc.lpfnWndProc=WndProc;wc.hInstance=h;wc.lpszClassName=L"IKO_MODERN_WINDOW";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);wc.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);RegisterClassW(&wc);
    HWND w=CreateWindowW(wc.lpszClassName,L"IKO Launcher",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,CW_USEDEFAULT,CW_USEDEFAULT,990,750,nullptr,nullptr,h,nullptr);
    if(!w)return 1;ShowWindow(w,show);UpdateWindow(w);MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}return(int)msg.wParam;
}
