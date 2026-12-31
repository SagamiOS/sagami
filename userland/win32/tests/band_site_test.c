// Band-site test: CLSID_RebarBandSite (IBandSite +
// IDeskBarClient) and CLSID_BandSiteMenu (IShellService +
// IContextMenu3) through their real vtables, the way the tray
// drives them: SetDeskBarSite, GetWindow (rebar), SetOwner,
// AddBand/EnumBands/QueryBand/RemoveBand, SetBandSiteInfo
// round-trip, and honest failure for an unimplemented
// CGID_DeskBand Exec command. Exit: 0 PASS, 1 setup, 2 failed.
#include "test_ext.h"

typedef long HRESULT;
typedef struct {
    unsigned int Data1;
    unsigned short Data2;
    unsigned short Data3;
    unsigned char Data4[8];
} GUID;

#define S_OK ((HRESULT)0)
#define E_NOTIMPL ((HRESULT)0x80004001L)
#define COINIT_APARTMENTTHREADED 0x2
#define CLSCTX_INPROC_SERVER 0x1

static const GUID IID_IUnknown __attribute__((used)) = {0x00000000, 0x0000, 0x0000,
                                  {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID CLSID_RebarBandSite = {
    0xECD4FC4D, 0x521C, 0x11D0,
    {0xB7, 0x92, 0x00, 0xA0, 0xC9, 0x03, 0x12, 0xE1}};
static const GUID CLSID_BandSiteMenu = {
    0xECD4FC4E, 0x521C, 0x11D0,
    {0xB7, 0x92, 0x00, 0xA0, 0xC9, 0x03, 0x12, 0xE1}};
static const GUID IID_IBandSite = {0x4CF504B0, 0xDE96, 0x11D0,
                                   {0x8B, 0x3F, 0x00, 0xA0, 0xC9, 0x11,
                                    0xE8, 0xE5}};
static const GUID IID_IDeskBarClient = {
    0xEB0FE175, 0x1A3A, 0x11D0,
    {0x89, 0xB3, 0x00, 0xA0, 0xC9, 0x0A, 0x90, 0xAC}};
static const GUID IID_IShellService = {
    0x5836FB00, 0x8187, 0x11CF,
    {0xA1, 0x2B, 0x00, 0xAA, 0x00, 0x4A, 0xE8, 0x37}};
static const GUID IID_IContextMenu3 = {
    0xBCFCE0A0, 0xEC17, 0x11D0,
    {0x8D, 0x10, 0x00, 0xA0, 0xC9, 0x0F, 0x27, 0x19}};
static const GUID IID_IOleCommandTarget = {
    0xB722BCCB, 0x4E68, 0x101B,
    {0xA2, 0xBC, 0x00, 0xAA, 0x00, 0x40, 0x47, 0x70}};
static const GUID CGID_DeskBand = {0xEB0FE172, 0x1A3A, 0x11D0,
                                   {0x89, 0xB3, 0x00, 0xA0, 0xC9, 0x0A,
                                    0x90, 0xAC}};

typedef struct IUnknown IUnknown;
typedef struct {
    HRESULT (*QueryInterface)(IUnknown*, const GUID*, void**);
    unsigned long (*AddRef)(IUnknown*);
    unsigned long (*Release)(IUnknown*);
} IUnknownVtbl;
struct IUnknown {
    IUnknownVtbl* lpVtbl;
};

typedef struct IBandSite IBandSite;
typedef struct {
    HRESULT (*QueryInterface)(IBandSite*, const GUID*, void**);
    unsigned long (*AddRef)(IBandSite*);
    unsigned long (*Release)(IBandSite*);
    HRESULT (*AddBand)(IBandSite*, IUnknown*);
    HRESULT (*EnumBands)(IBandSite*, unsigned int, unsigned long*);
    HRESULT (*QueryBand)(IBandSite*, unsigned long, void**,
                         unsigned long*, unsigned short*, int);
    HRESULT (*SetBandState)(IBandSite*, unsigned long, unsigned long,
                            unsigned long);
    HRESULT (*RemoveBand)(IBandSite*, unsigned long);
    HRESULT (*GetBandObject)(IBandSite*, unsigned long, const GUID*,
                             void**);
    HRESULT (*SetBandSiteInfo)(IBandSite*, const unsigned long*);
    HRESULT (*GetBandSiteInfo)(IBandSite*, unsigned long*);
} IBandSiteVtbl;
struct IBandSite {
    IBandSiteVtbl* lpVtbl;
};

typedef struct IDeskBarClient IDeskBarClient;
typedef struct {
    HRESULT (*QueryInterface)(IDeskBarClient*, const GUID*, void**);
    unsigned long (*AddRef)(IDeskBarClient*);
    unsigned long (*Release)(IDeskBarClient*);
    HRESULT (*GetWindow)(IDeskBarClient*, HWND*);
    HRESULT (*ContextSensitiveHelp)(IDeskBarClient*, int);
    HRESULT (*SetDeskBarSite)(IDeskBarClient*, IUnknown*);
    HRESULT (*SetModeDBC)(IDeskBarClient*, unsigned long);
    HRESULT (*UIActivateDBC)(IDeskBarClient*, unsigned long);
    HRESULT (*GetSize)(IDeskBarClient*, unsigned long, RECT*);
} IDeskBarClientVtbl;
struct IDeskBarClient {
    IDeskBarClientVtbl* lpVtbl;
};

typedef struct IShellService IShellService;
typedef struct {
    HRESULT (*QueryInterface)(IShellService*, const GUID*, void**);
    unsigned long (*AddRef)(IShellService*);
    unsigned long (*Release)(IShellService*);
    HRESULT (*SetOwner)(IShellService*, IUnknown*);
} IShellServiceVtbl;
struct IShellService {
    IShellServiceVtbl* lpVtbl;
};

typedef struct IOleCommandTarget IOleCommandTarget;
typedef struct {
    HRESULT (*QueryInterface)(IOleCommandTarget*, const GUID*, void**);
    unsigned long (*AddRef)(IOleCommandTarget*);
    unsigned long (*Release)(IOleCommandTarget*);
    HRESULT (*QueryStatus)(IOleCommandTarget*, const GUID*,
                           unsigned long, void*, void*);
    HRESULT (*Exec)(IOleCommandTarget*, const GUID*, unsigned long,
                    unsigned long, void*, void*);
} IOleCommandTargetVtbl;
struct IOleCommandTarget {
    IOleCommandTargetVtbl* lpVtbl;
};

__declspec(dllimport) HRESULT CoInitializeEx(void*, unsigned long);
__declspec(dllimport) void CoUninitialize(void);
__declspec(dllimport) HRESULT CoCreateInstance(const GUID*, IUnknown*,
                                               unsigned long,
                                               const GUID*, void**);

// Aggregating outer unknown for the COM aggregation checks:
// its QueryInterface forwards band-site interfaces to the inner
// non-delegating unknown, like the tray wrapper does.
static IUnknown* agg_inner;
static long agg_refs;
static HRESULT agg_qi(IUnknown* self, const GUID* iid, void** out) {
    (void)self;
    if (!out) return (HRESULT)0x80004003L;
    *out = NULL;
    if (iid->Data1 == 0 && iid->Data2 == 0 && iid->Data3 == 0) {
        ++agg_refs;
        *out = self;
        return S_OK;
    }
    if (!agg_inner) return (HRESULT)0x80004002L;
    return agg_inner->lpVtbl->QueryInterface(agg_inner, iid, out);
}
static unsigned long agg_add_ref(IUnknown* self) {
    (void)self;
    return (unsigned long)++agg_refs;
}
static unsigned long agg_release(IUnknown* self) {
    (void)self;
    return (unsigned long)--agg_refs;
}
static IUnknownVtbl agg_vtbl = {agg_qi, agg_add_ref, agg_release};
static IUnknown agg_outer = {&agg_vtbl};

static int failures;
static char report[2048];
static int report_len;
static void check(int ok, const char* name) {
    const char* prefix = ok ? "PASS: " : "FAIL: ";
    for (int i = 0; prefix[i] && report_len < 2000; ++i)
        report[report_len++] = prefix[i];
    for (int i = 0; name[i] && report_len < 2000; ++i)
        report[report_len++] = name[i];
    report[report_len++] = '\n';
    report[report_len] = 0;
    if (!ok) ++failures;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp,
                                LPARAM lp) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HBRUSH brush = CreateSolidBrush(RGB(32, 40, 56));
        FillRect(dc, &rc, brush);
        DeleteObject(brush);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        RECT text_rc = {8, 8, 700, 200};
        DrawTextA(dc, report, -1, &text_rc, DT_LEFT);
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_DESTROY) {
        PostQuitMessage(failures ? 2 : 0);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE prev, LPSTR cmd,
                   int show) {
    (void)prev;
    (void)cmd;
    (void)show;
    check(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED) == S_OK,
          "CoInitializeEx");

    IBandSite* site = NULL;
    check(CoCreateInstance(&CLSID_RebarBandSite, NULL,
                           CLSCTX_INPROC_SERVER, &IID_IBandSite,
                           (void**)&site) == S_OK &&
              site,
          "CoCreateInstance RebarBandSite IBandSite");
    IDeskBarClient* client = NULL;
    check(site &&
              site->lpVtbl->QueryInterface(site, &IID_IDeskBarClient,
                                           (void**)&client) == S_OK &&
              client,
          "QI IDeskBarClient");
    HWND rebar = NULL;
    check(client &&
              client->lpVtbl->SetDeskBarSite(client,
                                             (IUnknown*)site) == S_OK,
          "SetDeskBarSite");
    check(client &&
              client->lpVtbl->GetWindow(client, &rebar) == S_OK &&
              rebar,
          "IDeskBarClient GetWindow gives rebar");
    RECT size = {0, 0, 0, 0};
    check(client &&
              client->lpVtbl->GetSize(client, 0, &size) == S_OK,
          "IDeskBarClient GetSize");

    unsigned long info[3] = {3, 0x10, 0x20};
    check(site && site->lpVtbl->SetBandSiteInfo(site, info) == S_OK,
          "SetBandSiteInfo");
    unsigned long info_back[3] = {3, 0, 0};
    check(site &&
              site->lpVtbl->GetBandSiteInfo(site, info_back) == S_OK &&
                  info_back[1] == 0x10 && info_back[2] == 0x20,
          "GetBandSiteInfo round-trip");

    unsigned long count = 99;
    check(site &&
              site->lpVtbl->EnumBands(site, 0xFFFFFFFFu, &count) ==
                      S_OK &&
                  count == 0,
          "EnumBands count starts at 0");
    check(site && site->lpVtbl->AddBand(site, (IUnknown*)site) == S_OK,
          "AddBand");
    count = 99;
    check(site &&
              site->lpVtbl->EnumBands(site, 0xFFFFFFFFu, &count) ==
                      S_OK &&
                  count == 1,
          "EnumBands count is 1 after AddBand");
    unsigned long band_id = 0;
    check(site &&
              site->lpVtbl->EnumBands(site, 0, &band_id) == S_OK,
          "EnumBands first band id");
    check(site && site->lpVtbl->RemoveBand(site, band_id) == S_OK,
          "RemoveBand");

    IOleCommandTarget* target = NULL;
    check(site &&
              site->lpVtbl->QueryInterface(site,
                                           &IID_IOleCommandTarget,
                                           (void**)&target) == S_OK &&
              target,
          "QI IOleCommandTarget");
    check(target &&
              target->lpVtbl->Exec(target, &CGID_DeskBand, 4, 0, NULL,
                                   NULL) == S_OK,
          "Exec DBID_DELAYINIT");
    check(target &&
              target->lpVtbl->Exec(target, &CGID_DeskBand, 2, 0, NULL,
                                   NULL) == E_NOTIMPL,
          "Exec DBID_MAXIMIZEBAND is honestly E_NOTIMPL");

    IUnknown* menu = NULL;
    check(CoCreateInstance(&CLSID_BandSiteMenu, NULL,
                           CLSCTX_INPROC_SERVER, &IID_IContextMenu3,
                           (void**)&menu) == S_OK &&
              menu,
          "CoCreateInstance BandSiteMenu IContextMenu3");
    IShellService* service = NULL;
    check(menu &&
              menu->lpVtbl->QueryInterface(menu, &IID_IShellService,
                                           (void**)&service) == S_OK &&
              service,
          "QI IShellService");
    check(service &&
              service->lpVtbl->SetOwner(service, (IUnknown*)site) ==
                  S_OK,
          "IShellService SetOwner");

    // COM aggregation: CoCreateInstance with an outer unknown
    // returns the non-delegating unknown; interfaces obtained
    // through it delegate AddRef/Release to the outer object,
    // and QueryInterface(IID_IUnknown) on them returns the
    // outer identity. Without this the aggregator is destroyed
    // while still in use.
    agg_refs = 1;
    agg_inner = NULL;
    check(CoCreateInstance(&CLSID_RebarBandSite, &agg_outer,
                           CLSCTX_INPROC_SERVER, &IID_IUnknown,
                           (void**)&agg_inner) == S_OK &&
              agg_inner && agg_inner != &agg_outer,
          "aggregated CoCreateInstance returns inner unknown");
    IBandSite* agg_site = NULL;
    long refs_before = agg_refs;
    check(agg_inner &&
              agg_inner->lpVtbl->QueryInterface(
                  agg_inner, &IID_IBandSite, (void**)&agg_site) ==
                  S_OK &&
              agg_site && agg_refs == refs_before + 1,
          "inner QI IBandSite AddRefs the outer object");
    IUnknown* identity = NULL;
    check(agg_site &&
              agg_site->lpVtbl->QueryInterface(agg_site,
                                               &IID_IUnknown,
                                               (void**)&identity) ==
                      S_OK &&
                  identity == &agg_outer,
          "aggregated identity is the outer unknown");
    if (identity) identity->lpVtbl->Release(identity);
    if (agg_site) agg_site->lpVtbl->Release(agg_site);
    check(agg_refs == refs_before,
          "aggregated Release delegates to the outer object");
    IUnknown* inner_identity = NULL;
    check(agg_inner &&
              agg_inner->lpVtbl->QueryInterface(
                  agg_inner, &IID_IUnknown,
                  (void**)&inner_identity) == S_OK &&
                  inner_identity == agg_inner,
          "non-delegating unknown identity is itself");
    if (inner_identity)
        inner_identity->lpVtbl->Release(inner_identity);
    if (agg_inner) agg_inner->lpVtbl->Release(agg_inner);
    agg_inner = NULL;

    WNDCLASSA wc = {0};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.lpszClassName = "SagamiBandSiteTestWnd";
    RegisterClassA(&wc);
    HWND hwnd = CreateWindowExA(0, "SagamiBandSiteTestWnd",
                                "BandSite test", WS_OVERLAPPEDWINDOW,
                                40, 40, 720, 240, NULL, NULL,
                                hInstance, NULL);
    check(hwnd != NULL, "test window");
    if (!hwnd) return 1;
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    if (service) service->lpVtbl->Release(service);
    if (menu) menu->lpVtbl->Release(menu);
    if (target) target->lpVtbl->Release(target);
    if (client) client->lpVtbl->Release(client);
    if (site) site->lpVtbl->Release(site);
    CoUninitialize();
    return failures ? 2 : 0;
}
