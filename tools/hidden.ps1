# Runs a program with real windows on a desktop of its own, so nothing appears on the screen or takes the keyboard.
# Ends with the program's exit code. Everything it prints goes to -Log.
# If it takes too long it is stopped, and the words in its windows are listed: often a message waits for an answer.
param([Parameter(Mandatory)][string]$Program, [string]$Arguments = '', [Parameter(Mandatory)][string]$Log, [int]$Seconds = 180)
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System;
using System.ComponentModel;
using System.Runtime.InteropServices;
public static class HiddenDesktop {
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)] struct Startup { public int cb; public string r, desktop, title; public int x, y, w, h, cw, ch, fill, flags; public short show, r2; public IntPtr r3, input, output, error; }
    [StructLayout(LayoutKind.Sequential)] struct Info { public IntPtr process, thread; public int pid, tid; }
    [StructLayout(LayoutKind.Sequential)] struct Security { public int length; public IntPtr descriptor; public int inherit; }
    [DllImport("user32", CharSet = CharSet.Unicode, SetLastError = true)] static extern IntPtr CreateDesktopW(string name, IntPtr a, IntPtr b, int flags, uint access, IntPtr c);
    [DllImport("user32")] static extern bool CloseDesktop(IntPtr d);
    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)] static extern IntPtr CreateFileW(string name, uint access, int share, ref Security s, int how, int flags, IntPtr t);
    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)] static extern bool CreateProcessW(string app, System.Text.StringBuilder line, IntPtr a, IntPtr b, bool inherit, int flags, IntPtr env, string dir, ref Startup s, out Info i);
    [DllImport("kernel32")] static extern uint WaitForSingleObject(IntPtr h, uint ms);
    [DllImport("kernel32")] static extern bool GetExitCodeProcess(IntPtr h, out int code);
    [DllImport("kernel32")] static extern bool TerminateProcess(IntPtr h, int code);
    [DllImport("kernel32")] static extern bool CloseHandle(IntPtr h);
    delegate bool Visit(IntPtr window, IntPtr x);
    [DllImport("user32")] static extern bool EnumDesktopWindows(IntPtr desktop, Visit v, IntPtr x);
    [DllImport("user32")] static extern bool EnumChildWindows(IntPtr window, Visit v, IntPtr x);
    [DllImport("user32")] static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern int InternalGetWindowText(IntPtr window, System.Text.StringBuilder text, int size);
    static void Show(IntPtr window, string before) {
        var text = new System.Text.StringBuilder(500);
        if (InternalGetWindowText(window, text, 500) > 0) Console.WriteLine(before + text);
    }
    public static int Run(string program, string arguments, string log, int seconds) {
        string name = "RiffGraph-" + Guid.NewGuid().ToString("N");
        IntPtr desktop = CreateDesktopW(name, IntPtr.Zero, IntPtr.Zero, 0, 0x10000000, IntPtr.Zero);
        if (desktop == IntPtr.Zero) throw new Win32Exception();
        var security = new Security { length = Marshal.SizeOf<Security>(), inherit = 1 };
        IntPtr file = CreateFileW(log, 0x40000000, 3, ref security, 2, 0, IntPtr.Zero);
        if (file == new IntPtr(-1)) throw new Win32Exception();
        var startup = new Startup { cb = Marshal.SizeOf<Startup>(), desktop = name, flags = 0x100, output = file, error = file };
        Info info;
        bool ok = CreateProcessW(null, new System.Text.StringBuilder("\"" + program + "\" " + arguments), IntPtr.Zero, IntPtr.Zero, true, 0x08000000, IntPtr.Zero, null, ref startup, out info);
        int error = Marshal.GetLastWin32Error(), code = -1;
        if (ok) {
            if (WaitForSingleObject(info.process, (uint)seconds * 1000) != 0) {
                EnumDesktopWindows(desktop, (w, x) => {
                    if (IsWindowVisible(w)) { Show(w, "still open: "); EnumChildWindows(w, (c, y) => { Show(c, "    "); return true; }, IntPtr.Zero); }
                    return true;
                }, IntPtr.Zero);
                TerminateProcess(info.process, -2);
            }
            WaitForSingleObject(info.process, 5000);
            GetExitCodeProcess(info.process, out code);
            CloseHandle(info.process); CloseHandle(info.thread);
        }
        CloseHandle(file); CloseDesktop(desktop);
        if (!ok) throw new Win32Exception(error);
        return code;
    }
}
'@
exit [HiddenDesktop]::Run($Program, $Arguments, [IO.Path]::GetFullPath($Log), $Seconds)
