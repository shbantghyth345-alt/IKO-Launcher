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

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")
namespace fs = std::filesystem;

static HWND g_user, g_version, g_status, g_launch, g_ms, g_mods, g_add, g_toggle, g_remove, g_folder;
static const wchar_t* VERSIONS[] = {L"1.21.8", L"1.21.11", L"26.1.2", L"26.2", L"26.3", L"26.4"};
static std::wstring rootDir() { wchar_t p[MAX_PATH]{}; GetModuleFileNameW(nullptr,p,MAX_PATH); return fs::path(p).parent_path().wstring(); }
static std::wstring selectedVersion();
static fs::path modsDir() { return fs::path(rootDir())/L"mods"/selectedVersion(); }
static fs::path disabledDir() { return modsDir()/L"disabled"; }
static void status(const std::wstring& s) { SetWindowTextW(g_status,s.c_str()); }
static std::wstring selectedVersion() { int i=(int)SendMessageW(g_version,CB_GETCURSEL,0,0); return (i>=0&&i<6)?VERSIONS[i]:VERSIONS[0]; }
static void refreshMods() {
    SendMessageW(g_mods,LB_RESETCONTENT,0,0);
    std::error_code ec; fs::create_directories(modsDir(),ec); fs::create_directories(disabledDir(),ec);
    for (auto const& e: fs::directory_iterator(modsDir(),ec)) {
        if(ec) break; if(!e.is_regular_file() || e.path().extension()!=L".jar") continue;
        std::wstring item=L"[مفعّل] "+e.path().filename().wstring(); SendMessageW(g_mods,LB_ADDSTRING,0,(LPARAM)item.c_str());
    }
    for (auto const& e: fs::directory_iterator(disabledDir(),ec)) {
        if(ec) break; if(!e.is_regular_file() || e.path().extension()!=L".jar") continue;
        std::wstring item=L"[معطّل] "+e.path().filename().wstring(); SendMessageW(g_mods,LB_ADDSTRING,0,(LPARAM)item.c_str());
    }
    if(SendMessageW(g_mods,LB_GETCOUNT,0,0)==0) SendMessageW(g_mods,LB_ADDSTRING,0,(LPARAM)L"لا توجد مودات لهذا الإصدار بعد.");
}
static std::wstring selectedModName() {
    int i=(int)SendMessageW(g_mods,LB_GETCURSEL,0,0); if(i==LB_ERR) return L"";
    wchar_t buf[1024]{}; SendMessageW(g_mods,LB_GETTEXT,i,(LPARAM)buf); std::wstring s=buf;
    if(s.rfind(L"[مفعّل] ",0)==0) return s.substr(8);
    if(s.rfind(L"[معطّل] ",0)==0) return s.substr(8);
    return L"";
}
static bool isSelectedDisabled() { int i=(int)SendMessageW(g_mods,LB_GETCURSEL,0,0); if(i==LB_ERR)return false; wchar_t b[1024]{}; SendMessageW(g_mods,LB_GETTEXT,i,(LPARAM)b); return std::wstring(b).rfind(L"[معطّل] ",0)==0; }
static void addMod() {
    wchar_t file[MAX_PATH]{}; OPENFILENAMEW ofn{}; ofn.lStructSize=sizeof(ofn); ofn.hwndOwner=GetActiveWindow(); ofn.lpstrFilter=L"Minecraft mods (*.jar)\0*.jar\0All files (*.*)\0*.*\0"; ofn.lpstrFile=file; ofn.nMaxFile=MAX_PATH; ofn.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST; ofn.lpstrTitle=L"اختر ملف المود بصيغة JAR";
    if(!GetOpenFileNameW(&ofn)) return;
    try { fs::create_directories(modsDir()); fs::path dest=modsDir()/fs::path(file).filename(); if(fs::exists(dest)){status(L"يوجد مود بهذا الاسم مسبقاً.");return;} fs::copy_file(file,dest); refreshMods(); status(L"تمت إضافة المود. تأكد من توافقه مع إصدار اللعبة والمحمل."); }
    catch(...) { status(L"تعذرت إضافة المود. تحقق من صلاحيات المجلد."); }
}
static void toggleMod() {
    auto name=selectedModName(); if(name.empty()){status(L"اختر موداً من القائمة أولاً.");return;}
    try { fs::path from=isSelectedDisabled()?disabledDir()/name:modsDir()/name; fs::path to=isSelectedDisabled()?modsDir()/name:disabledDir()/name; if(fs::exists(to)){status(L"يوجد ملف بالاسم نفسه في المجلد الآخر.");return;} fs::rename(from,to); refreshMods(); status(L"تم تغيير حالة المود."); }
    catch(...){status(L"تعذر تغيير حالة المود.");}
}
static void removeMod() {
    auto name=selectedModName(); if(name.empty()){status(L"اختر موداً من القائمة أولاً.");return;}
    fs::path p=isSelectedDisabled()?disabledDir()/name:modsDir()/name; if(MessageBoxW(GetActiveWindow(),(L"هل تريد حذف المود؟\n"+name).c_str(),L"تأكيد الحذف",MB_YESNO|MB_ICONQUESTION)!=IDYES)return;
    std::error_code ec; fs::remove(p,ec); refreshMods(); status(ec?L"تعذر حذف المود.":L"تم حذف المود.");
}
static void openModsFolder() { std::error_code ec; fs::create_directories(modsDir(),ec); ShellExecuteW(nullptr,L"open",modsDir().c_str(),nullptr,nullptr,SW_SHOWNORMAL); }
static void launchGame() {
    wchar_t name[128]{}; GetWindowTextW(g_user,name,127); std::wstring username=name;
    if(username.empty()){status(L"اكتب اسم اللاعب أولاً.");return;}
    for(wchar_t c:username) if(!(iswalnum(c)||c==L'_')){status(L"اسم اللاعب يجب أن يحتوي أحرفاً وأرقاماً وشرطة سفلية فقط.");return;}
    auto ver=selectedVersion(); fs::path jar=fs::path(rootDir())/L"versions"/ver/(ver+L".jar");
    if(!fs::exists(jar)){status(L"ملف الإصدار غير موجود.");return;}
    status(L"هذه نسخة واجهة أولية: لا يمكن تشغيل JAR وحده. يلزم تثبيت بيانات الإصدار والمكتبات وملفات الأصول وبناء أمر التشغيل الصحيح.");
}
static void createControls(HWND w) {
    HFONT f=(HFONT)GetStockObject(DEFAULT_GUI_FONT);
    auto label=[&](const wchar_t*t,int x,int y,int ww,int hh){HWND h=CreateWindowW(L"STATIC",t,WS_CHILD|WS_VISIBLE|SS_RIGHT,x,y,ww,hh,w,nullptr,nullptr,nullptr);SendMessageW(h,WM_SETFONT,(WPARAM)f,TRUE);return h;};
    auto button=[&](const wchar_t*t,int id,int x,int y,int ww){HWND h=CreateWindowW(L"BUTTON",t,WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON,x,y,ww,30,w,(HMENU)(INT_PTR)id,nullptr,nullptr);SendMessageW(h,WM_SETFONT,(WPARAM)f,TRUE);return h;};
    label(L"IKO Launcher",20,14,560,30);
    label(L"اسم اللاعب (Offline)",20,52,560,22);
    g_user=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"Player",WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL|ES_RIGHT,20,76,560,28,w,(HMENU)101,nullptr,nullptr);SendMessageW(g_user,WM_SETFONT,(WPARAM)f,TRUE);
    label(L"إصدار Minecraft",20,112,560,22);
    g_version=CreateWindowW(WC_COMBOBOXW,L"",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST|WS_VSCROLL,20,137,560,180,w,(HMENU)102,nullptr,nullptr);
    for(auto v:VERSIONS)SendMessageW(g_version,CB_ADDSTRING,0,(LPARAM)v);SendMessageW(g_version,CB_SETCURSEL,0,0);SendMessageW(g_version,WM_SETFONT,(WPARAM)f,TRUE);
    g_launch=button(L"تشغيل Offline (غير مكتمل)",103,20,177,270); g_ms=button(L"تسجيل Microsoft (غير مفعّل)",104,300,177,280);EnableWindow(g_ms,FALSE);
    label(L"إدارة المودات — ملفات JAR الخاصة بالإصدار المحدد",20,220,560,22);
    g_mods=CreateWindowExW(WS_EX_CLIENTEDGE,L"LISTBOX",L"",WS_CHILD|WS_VISIBLE|LBS_NOTIFY|WS_VSCROLL|LBS_NOINTEGRALHEIGHT,20,247,560,145,w,(HMENU)105,nullptr,nullptr);SendMessageW(g_mods,WM_SETFONT,(WPARAM)f,TRUE);
    g_add=button(L"إضافة مود",106,20,402,130);g_toggle=button(L"تفعيل / تعطيل",107,160,402,130);g_remove=button(L"حذف",108,300,402,130);g_folder=button(L"فتح مجلد المودات",109,440,402,140);
    g_status=CreateWindowW(L"STATIC",L"المودات تحفظ في mods\\اسم-الإصدار. يجب استخدام Forge/Fabric/NeoForge المناسب لتشغيلها.",WS_CHILD|WS_VISIBLE|SS_RIGHT,20,445,560,48,w,nullptr,nullptr,nullptr);SendMessageW(g_status,WM_SETFONT,(WPARAM)f,TRUE);
    refreshMods();
}
static LRESULT CALLBACK WndProc(HWND w,UINT m,WPARAM a,LPARAM b){switch(m){case WM_CREATE:createControls(w);return 0;case WM_COMMAND:switch(LOWORD(a)){case 103:launchGame();break;case 106:addMod();break;case 107:toggleMod();break;case 108:removeMod();break;case 109:openModsFolder();break;case 102:if(HIWORD(a)==CBN_SELCHANGE)refreshMods();break;}return 0;case WM_DESTROY:PostQuitMessage(0);return 0;}return DefWindowProcW(w,m,a,b);}
int WINAPI wWinMain(HINSTANCE h,HINSTANCE,PWSTR,int n){INITCOMMONCONTROLSEX ic{sizeof(ic),ICC_STANDARD_CLASSES};InitCommonControlsEx(&ic);WNDCLASSW wc{};wc.lpfnWndProc=WndProc;wc.hInstance=h;wc.lpszClassName=L"IKO_CPP_WINDOW";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);RegisterClassW(&wc);HWND w=CreateWindowW(wc.lpszClassName,L"IKO Launcher",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,CW_USEDEFAULT,CW_USEDEFAULT,620,545,nullptr,nullptr,h,nullptr);if(!w)return 1;ShowWindow(w,n);UpdateWindow(w);MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}return(int)msg.wParam;}
