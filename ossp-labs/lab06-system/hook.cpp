// Параметры командной строки:
//   -log    <файл>       журнал
//   -csv    <файл>       результаты авто-эксперимента
//   -timer  <мс>         интервал таймера окна
//   -runs   <N>          число запусков каждой конфигурации
//   -counts 20,100,500   количества PostMessage в эксперименте
//   -auto                сразу выполнить эксперименты и закрыть окно
#define UNICODE
#define _UNICODE
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <wchar.h>

#define WM_TEST  (WM_APP + 1)   // специально генерируемые сообщения
#define WM_AUTO  (WM_APP + 2)   // запуск авто-эксперимента
#define ID_TIMER 1

enum { ID_INSTALL = 101, ID_REMOVE, ID_POST20, ID_POST100, ID_POST500, ID_RESET, ID_AUTO, ID_STATUS };
enum { CAT_CUSTOM, CAT_TIMER, CAT_MOUSE, CAT_KEYBOARD, CAT_PAINT, CAT_OTHER, CAT_COUNT };

const wchar_t* g_catNames[CAT_COUNT] = { L"custom", L"timer", L"mouse", L"keyboard", L"paint", L"other" };

// параметры
wchar_t g_logPath[MAX_PATH] = L"hook.log";
wchar_t g_csvPath[MAX_PATH] = L"results.csv";
int  g_timerMs = 1000;
int  g_runs = 3;
int  g_counts[8] = { 20, 100, 500 };
int  g_nCounts = 3;
bool g_autoStart = false;

// состояние
HHOOK  g_hook = NULL;
HWND   g_hwnd = NULL, g_status = NULL;
FILE*  g_log = NULL;
bool   g_auto = false;
long   g_cat[CAT_COUNT];
long   g_total = 0;
long   g_wndTest = 0;
double g_firstCustom = -1, g_lastCustom = -1;
LARGE_INTEGER g_freq, g_t0;

double Now()   // мс от старта программы
{
    LARGE_INTEGER n;
    QueryPerformanceCounter(&n);
    return (n.QuadPart - g_t0.QuadPart) * 1000.0 / g_freq.QuadPart;
}

// журнал
void Log(const wchar_t* fmt, ...)
{
    if (!g_log) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t buf[512];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf(buf, 511, fmt, ap);
    va_end(ap);
    buf[511] = 0;
    fwprintf(g_log, L"[%02d:%02d:%02d.%03d] %ls\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, buf);
    if (!g_auto) fflush(g_log);
}

void ReportError(const wchar_t* func, const wchar_t* operation)
{
    DWORD err = GetLastError();
    wchar_t text[256] = L"";
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, err, 0, text, 255, NULL);
    Log(L"%ls op=%ls status=FAIL error=%lu (%ls)", func, operation, err, text);
    wchar_t msg[512];
    _snwprintf(msg, 511, L"Функция: %ls\nОперация: %ls\nКод ошибки: %lu\n%ls", func, operation, err, text);
    MessageBoxW(g_hwnd, msg, L"Ошибка", MB_OK | MB_ICONERROR);
}

// классификация
int Classify(UINT m)
{
    if (m == WM_TEST) return CAT_CUSTOM;
    if (m == WM_TIMER) return CAT_TIMER;
    if (m >= WM_MOUSEFIRST && m <= WM_MOUSELAST) return CAT_MOUSE;
    if (m >= WM_NCMOUSEMOVE && m <= WM_NCMBUTTONDBLCLK) return CAT_MOUSE;
    if (m >= WM_KEYFIRST && m <= WM_KEYLAST) return CAT_KEYBOARD;
    if (m == WM_PAINT) return CAT_PAINT;
    return CAT_OTHER;
}

// перехватчик
LRESULT CALLBACK GetMsgProc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode < 0)
        return CallNextHookEx(g_hook, nCode, wParam, lParam);

    // только сообщения, реально извлеченные из очереди
    if (nCode == HC_ACTION && wParam == PM_REMOVE) {
        MSG* msg = (MSG*)lParam;
        int c = Classify(msg->message);
        double ms = Now();
        g_cat[c]++;
        g_total++;
        if (c == CAT_CUSTOM) {
            if (g_firstCustom < 0) g_firstCustom = ms;
            g_lastCustom = ms;
        }
        Log(L"HOOK_MSG msg=0x%04X cat=%ls t=%.3fms", msg->message, g_catNames[c], ms);
    }
    return CallNextHookEx(g_hook, nCode, wParam, lParam);
}

// действия
void UpdateStatus()
{
    if (!g_status) return;
    wchar_t s[512];
    _snwprintf(s, 511, L"Hook: %ls | total=%ld | custom=%ld timer=%ld mouse=%ld keyboard=%ld paint=%ld other=%ld | WM_TEST в wndproc=%ld",
        g_hook ? L"ON" : L"OFF", g_total,
        g_cat[CAT_CUSTOM], g_cat[CAT_TIMER], g_cat[CAT_MOUSE],
        g_cat[CAT_KEYBOARD], g_cat[CAT_PAINT], g_cat[CAT_OTHER], g_wndTest);
    SetWindowTextW(g_status, s);
}

void InstallHook()
{
    if (g_hook) return;
    // только поток собственного приложения
    g_hook = SetWindowsHookExW(WH_GETMESSAGE, GetMsgProc, NULL, GetCurrentThreadId());
    if (!g_hook) { ReportError(L"SetWindowsHookEx", L"install WH_GETMESSAGE"); return; }
    Log(L"HOOK_INSTALL status=OK");
}

void RemoveHook()
{
    if (!g_hook) return;
    if (!UnhookWindowsHookEx(g_hook))
        ReportError(L"UnhookWindowsHookEx", L"remove WH_GETMESSAGE");
    else
        Log(L"HOOK_REMOVE status=OK total=%ld", g_total);
    g_hook = NULL;
}

void PostTest(int n)
{
    Log(L"POST_BEGIN count=%d", n);
    for (int i = 0; i < n; i++) {
        if (!PostMessageW(g_hwnd, WM_TEST, (WPARAM)i, 0)) {
            ReportError(L"PostMessage", L"post WM_TEST");
            break;
        }
    }
    Log(L"POST_END count=%d", n);
}

void ResetCounters()
{
    for (int i = 0; i < CAT_COUNT; i++) g_cat[i] = 0;
    g_total = 0;
    g_wndTest = 0;
    g_firstCustom = g_lastCustom = -1;
    Log(L"COUNTERS_RESET");
}

// авто-эксперимент
// обрабатываем сообщения, пока до оконной процедуры не дойдет target сообщений WM_TEST
void Pump(long target)
{
    double start = Now();
    MSG m;
    while (g_wndTest < target && Now() - start < 10000) {
        while (PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) { PostQuitMessage((int)m.wParam); return; }
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        if (g_wndTest < target) Sleep(1);
    }
}

void RunExperiments()
{
    g_auto = true;
    FILE* csv = _wfopen(g_csvPath, L"w");
    if (!csv) { ReportError(L"_wfopen", L"open csv file"); g_auto = false; return; }
    fprintf(csv, "count,run,custom_hook,wndproc,total_hook,timer,mouse,keyboard,paint,other,"
                 "hook_span_ms,total_ms,custom_after_remove,wndproc_after_remove,stopped,ok\n");

    for (int ci = 0; ci < g_nCounts; ci++) {
        int n = g_counts[ci];
        for (int run = 1; run <= g_runs; run++) {
            Log(L"EXP_BEGIN count=%d run=%d", n, run);
            ResetCounters();
            InstallHook();

            double t0 = Now();
            PostTest(n);
            Pump(n);
            double t1 = Now();

            long customHook = g_cat[CAT_CUSTOM];
            long wnd = g_wndTest;
            long totalBefore = g_total;
            long cat[CAT_COUNT];
            for (int i = 0; i < CAT_COUNT; i++) cat[i] = g_cat[i];
            double span = (g_firstCustom >= 0) ? g_lastCustom - g_firstCustom : 0;

            // снимаем хук и шлем те же сообщения еще раз
            RemoveHook();
            g_wndTest = 0;
            PostTest(n);
            Pump(n);
            long wnd2 = g_wndTest;
            bool stopped = (g_total == totalBefore && g_cat[CAT_CUSTOM] == customHook);
            bool ok = (customHook == n && wnd == n && wnd2 == n && stopped);

            fprintf(csv, "%d,%d,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%.3f,%.3f,%ld,%ld,%d,%d\n",
                n, run, customHook, wnd, totalBefore,
                cat[CAT_TIMER], cat[CAT_MOUSE], cat[CAT_KEYBOARD], cat[CAT_PAINT], cat[CAT_OTHER],
                span, t1 - t0, g_cat[CAT_CUSTOM], wnd2, stopped ? 1 : 0, ok ? 1 : 0);
            Log(L"EXP_END count=%d run=%d custom=%ld wndproc=%ld stopped=%d ok=%d total_ms=%.3f",
                n, run, customHook, wnd, stopped ? 1 : 0, ok ? 1 : 0, t1 - t0);
        }
    }
    fclose(csv);
    g_auto = false;
    if (g_log) fflush(g_log);
    UpdateStatus();
}

// парсинг параметров
void ParseArgs()
{
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) { ReportError(L"CommandLineToArgvW", L"parse command line"); return; }
    for (int i = 1; i < argc; i++) {
        if (!wcscmp(argv[i], L"-log") && i + 1 < argc)        wcsncpy(g_logPath, argv[++i], MAX_PATH - 1);
        else if (!wcscmp(argv[i], L"-csv") && i + 1 < argc)   wcsncpy(g_csvPath, argv[++i], MAX_PATH - 1);
        else if (!wcscmp(argv[i], L"-timer") && i + 1 < argc) g_timerMs = _wtoi(argv[++i]);
        else if (!wcscmp(argv[i], L"-runs") && i + 1 < argc)  g_runs = _wtoi(argv[++i]);
        else if (!wcscmp(argv[i], L"-auto"))                  g_autoStart = true;
        else if (!wcscmp(argv[i], L"-counts") && i + 1 < argc) {
            wchar_t* p = argv[++i];
            g_nCounts = 0;
            while (*p && g_nCounts < 8) {
                g_counts[g_nCounts++] = (int)wcstol(p, &p, 10);
                if (*p == L',') p++; else break;
            }
        }
    }
    LocalFree(argv);
    if (g_timerMs < 10) g_timerMs = 1000;
    if (g_runs < 1) g_runs = 3;
}

// окно
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        CreateWindowW(L"BUTTON", L"Установить хук",  WS_CHILD | WS_VISIBLE, 10, 10, 140, 30, hwnd, (HMENU)ID_INSTALL, NULL, NULL);
        CreateWindowW(L"BUTTON", L"Снять хук",       WS_CHILD | WS_VISIBLE, 160, 10, 140, 30, hwnd, (HMENU)ID_REMOVE, NULL, NULL);
        CreateWindowW(L"BUTTON", L"Сброс счетчиков", WS_CHILD | WS_VISIBLE, 310, 10, 140, 30, hwnd, (HMENU)ID_RESET, NULL, NULL);
        CreateWindowW(L"BUTTON", L"Авто-эксперимент",WS_CHILD | WS_VISIBLE, 460, 10, 140, 30, hwnd, (HMENU)ID_AUTO, NULL, NULL);
        CreateWindowW(L"BUTTON", L"Послать 20",      WS_CHILD | WS_VISIBLE, 10, 50, 140, 30, hwnd, (HMENU)ID_POST20, NULL, NULL);
        CreateWindowW(L"BUTTON", L"Послать 100",     WS_CHILD | WS_VISIBLE, 160, 50, 140, 30, hwnd, (HMENU)ID_POST100, NULL, NULL);
        CreateWindowW(L"BUTTON", L"Послать 500",     WS_CHILD | WS_VISIBLE, 310, 50, 140, 30, hwnd, (HMENU)ID_POST500, NULL, NULL);
        g_status = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE, 10, 95, 600, 60, hwnd, (HMENU)ID_STATUS, NULL, NULL);
        if (!SetTimer(hwnd, ID_TIMER, g_timerMs, NULL))
            ReportError(L"SetTimer", L"create timer");
        UpdateStatus();
        return 0;

    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_INSTALL: InstallHook(); break;
        case ID_REMOVE:  RemoveHook(); break;
        case ID_POST20:  PostTest(20); break;
        case ID_POST100: PostTest(100); break;
        case ID_POST500: PostTest(500); break;
        case ID_RESET:   ResetCounters(); break;
        case ID_AUTO:    RunExperiments(); break;
        }
        UpdateStatus();
        return 0;

    case WM_AUTO:
        RunExperiments();
        if (g_autoStart) DestroyWindow(hwnd);
        return 0;

    case WM_TEST:
        g_wndTest++;
        if (g_wndTest % 10 == 0 || g_wndTest <= 1) UpdateStatus();
        return 0;

    case WM_TIMER:
        UpdateStatus();
        return 0;

    case WM_DESTROY:
        KillTimer(hwnd, ID_TIMER);
        RemoveHook();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}


int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nShow)
{
    ParseArgs();
    g_log = _wfopen(g_logPath, L"w, ccs=UTF-8");
    QueryPerformanceFrequency(&g_freq);
    QueryPerformanceCounter(&g_t0);
    Log(L"APP_START timer=%dms runs=%d", g_timerMs, g_runs);

    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"HookClass";
    if (!RegisterClassW(&wc)) { ReportError(L"RegisterClass", L"register window class"); return 1; }

    g_hwnd = CreateWindowW(L"HookClass", L"WH_GETMESSAGE", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
                           100, 100, 640, 210, NULL, NULL, hInst, NULL);
    if (!g_hwnd) { ReportError(L"CreateWindow", L"create main window"); return 1; }
    ShowWindow(g_hwnd, nShow);
    UpdateWindow(g_hwnd);
    if (g_autoStart) PostMessageW(g_hwnd, WM_AUTO, 0, 0);

    MSG msg;
    BOOL r;
    while ((r = GetMessageW(&msg, NULL, 0, 0)) != 0) {
        if (r == -1) { ReportError(L"GetMessage", L"message loop"); break; }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    RemoveHook();
    Log(L"APP_EXIT");
    if (g_log) fclose(g_log);
    return 0;
}
