// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using System.Diagnostics;
using S2Arm.Launcher.Protocol;

namespace S2Arm.Launcher;

/// <summary>Linux 离线着色器设置：Darling 随 AppImage 带；Apple Metal Toolchain 一键下载（编译着色器用的是苹果的工具）。</summary>
public sealed partial class EnvironmentWindow
{
    private string L(string zh, string en) => language.StartsWith("zh", StringComparison.OrdinalIgnoreCase) ? zh : en;

    private Control LinuxMetalCard()
    {
        var panel = new StackPanel { Spacing = 8 };
        panel.Children.Add(Label(L("离线着色器", "Offline shaders"), 16));
        panel.Children.Add(new TextBlock
        {
            Text = L("出 iPhone 包时预先编好 Metal 着色器，首局不卡。需要一次下载 Apple 的 Metal Toolchain（约 672 MB，解压后约 240 MB）。编译着色器用的是苹果的工具。",
                     "Precompile Metal shaders while packing so the first launch does not stutter. This downloads Apple's Metal Toolchain (about 672 MB downloaded, about 240 MB installed) once. The shader compiler is Apple's tool."),
            FontSize = 13, Foreground = Brush.Parse("#A8A6A1"), TextWrapping = TextWrapping.Wrap
        });
        var status = new TextBlock { FontSize = 13, Foreground = Ink, TextWrapping = TextWrapping.Wrap };
        if (report is not null)
        {
            foreach (var check in report.Checks)
            {
                if (check.Id != "metal") continue;
                status.Text = B(check.Message);
                status.Foreground = check.Status == "ok" ? Ink : Brush.Parse("#F0C674");
                break;
            }
        }
        panel.Children.Add(status);
        var install = LinuxAction("metal.install", L("下载并安装离线着色器", "Download and install offline shaders"),
            async () => await InstallMetalAsync(status), !busy && !libraryBusy);
        install.HorizontalAlignment = HorizontalAlignment.Left;
        panel.Children.Add(install);
        return Card(panel);
    }

    /// <summary>Linux 专用按钮：文案是这一页自己的（不进共享登记表，免得只改 Windows 那边的文案表）。</summary>
    private Button LinuxAction(string id, string text, Action handler, bool enabled = true)
    {
        var button = new Button
        {
            Content = text, IsEnabled = enabled, Padding = new Thickness(16, 9),
            Background = Brush.Parse("#29292D"), Foreground = Ink, CornerRadius = new CornerRadius(8)
        };
        Avalonia.Automation.AutomationProperties.SetAutomationId(button, id);
        button.Click += (_, _) => handler();
        return button;
    }

    private async Task InstallMetalAsync(TextBlock status)
    {
        var script = Path.Combine(paths.Engine, "pack", "metal", "toolchain.py");
        if (!File.Exists(script) || EnvironmentProbe.BundleIncomplete(paths))
        {
            status.Text = L("应用内置引擎缺少下载器，请安装最新版 S2Arm。", "The bundled engine has no downloader; install the latest S2Arm.");
            return;
        }
        status.Text = L("正在下载并解压…（约 672 MB，解压后约 240 MB）", "Downloading and unpacking… (about 672 MB downloaded, about 240 MB installed)");
        // 与作业、环境检查同一个起法：先 source Runtime/raynex_env.sh（随包 python / ipsw / 7z 的 PATH，系统没有证书包时的 SSL_CERT_FILE），
        //   界面进程自己不带这套环境（AppRun 只导出 S2A_UI_RUNTIME / S2A_APPIMAGE_DIR / tools PATH）
        var info = new ProcessStartInfo("/bin/sh")
        {
            UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = true,
            WorkingDirectory = paths.Engine, StandardOutputEncoding = System.Text.Encoding.UTF8, StandardErrorEncoding = System.Text.Encoding.UTF8,
            Arguments = EnvironmentProbe.Arguments(paths, "", "python3 -X utf8 pack/metal/toolchain.py install")
        };
        info.Environment["S2A_UI_RUNTIME"] = Path.GetFullPath(paths.Runtime);
        info.Environment["S2A_UI_ENGINE"] = Path.GetFullPath(paths.Engine);
        try
        {
            using var process = new Process { StartInfo = info };
            process.Start();
            var stdout = await process.StandardOutput.ReadToEndAsync();
            var stderr = await process.StandardError.ReadToEndAsync();
            await process.WaitForExitAsync();
            if (process.ExitCode != 0)
            {
                status.Text = L("安装失败：", "Install failed: ") + (stderr.Length > 0 ? stderr.Trim() : stdout.Trim());
                return;
            }
            status.Text = L("已安装：", "Installed: ") + stdout.Trim();
            await CheckAsync();
        }
        catch (Exception error)
        {
            status.Text = L("安装失败：", "Install failed: ") + error.Message;
        }
    }
}
