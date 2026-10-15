// Portable Windows entry point. Starts the packaged game beside this launcher.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR arguments, int) {
    wchar_t path[32768] = {};
    if (!GetModuleFileNameW(nullptr, path, 32768)) return 1;
    std::wstring root(path);
    root.resize(root.find_last_of(L"\\/"));
    const std::wstring game = root + L"\\HarbinCharge\\Binaries\\Win64\\HarbinCharge.exe";
    std::wstring command = L"\"" + game + L"\" " + arguments;
    if(GetFileAttributesW((root+L"\\Computation\\output\\adapter-provenance.json").c_str())!=INVALID_FILE_ATTRIBUTES)command+=L" -LabMoscow";
    STARTUPINFOW startup{}; startup.cb = sizeof(startup);
    PROCESS_INFORMATION child{};
    if (!CreateProcessW(game.c_str(), command.data(), nullptr, nullptr, FALSE, 0,
                        nullptr, root.c_str(), &startup, &child)) {
        const std::wstring message = L"无法启动三维演示。请保留整个 Windows 文件夹及内部文件。\n错误码："
            + std::to_wstring(GetLastError());
        MessageBoxW(nullptr, message.c_str(), L"哈尔滨充电网络实验室", MB_OK | MB_ICONERROR);
        return 1;
    }
    CloseHandle(child.hThread); CloseHandle(child.hProcess);
    return 0;
}
