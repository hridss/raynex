// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Platform.Storage;
using S2Arm.Launcher.Protocol;

namespace S2Arm.Launcher;

public enum ImportKind { Games, Keys }

// 导入弹窗状态：欢迎页和游戏库页共用，在 EnvironmentWindow 字段里持有。
public sealed class ImportDialogState
{
    public ImportKind Kind;
    public bool Targeted;   // 拖拽高亮
    public ImportDialogState(ImportKind kind) { Kind = kind; }
}

public sealed partial class EnvironmentWindow
{
    // 欢迎页新手流程状态
    private string? welcomeGameId;
    private string[] pendingImportPaths = [];
    private bool keysRejected;
    private ImportDialogState? importDialog;
    private string importNotice = "";   // #797：添加成功但这款只有更新 / DLC、缺本体：弹窗不自动关，黄字说缺本体，玩家可以当场把本体拖进来
    private bool renderDeferred;   // 拖动途中到来的刷新，等松手或拖走再做

    private void RenderImportDialog(StackPanel body)
    {
        var dlg = importDialog!;
        var kind = dlg.Kind;
        var prefix = kind == ImportKind.Keys ? "welcome.sheet.keys." : "welcome.sheet.games.";
        string S(string id) => T(prefix + id);
        string C(string id) => T("welcome.sheet." + id);

        var panel = new StackPanel { Spacing = 0, MaxWidth = 560, HorizontalAlignment = HorizontalAlignment.Center };
        panel.Children.Add(Label(S("title"), 26));
        panel.Children.Add(new TextBlock { Text = S("what"), FontSize = 14, Foreground = Brush.Parse("#A8A6A1"),
            TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 6, 0, 20) });

        // 进行中：进度；否则拖拽区
        if (importBusy)
        {
            var running = new StackPanel { Spacing = 10, Height = 220,
                VerticalAlignment = VerticalAlignment.Center, HorizontalAlignment = HorizontalAlignment.Center };
            if (importJobName.Length > 0)
                running.Children.Add(Label(importJobName, 16));
            running.Children.Add(new ProgressBar { IsIndeterminate = true, Height = 4, MaxWidth = 380 });
            if (importJobMessage.Length > 0)
                running.Children.Add(new TextBlock { Text = importJobMessage, FontSize = 12.5,
                    Foreground = Brush.Parse("#A8A6A1"), TextWrapping = TextWrapping.Wrap });
            panel.Children.Add(running);
        }
        else if (libraryFailCode == LibraryChooseDrive && LibraryDrivePicker() is { } choose)
            panel.Children.Add(choose);   // 第一次建库先选盘（LibraryDrivePicker 选盘模式）：选好建完库再出拖拽区
        else
        {
            var zone = new Border
            {
                Height = 220, CornerRadius = new CornerRadius(16),
                Child = BuildDropZoneContent(kind, S, C)
            };
            // 拖动过程中只改这个控件的样子，不能 Render：Render 换掉控件后，松手事件发给旧控件，到不了这里
            zone.AddHandler(DragDrop.DragEnterEvent, (object? _, DragEventArgs e) => { e.DragEffects = DragDropEffects.Copy; SetDropTargeted(dlg, zone, true); });
            zone.AddHandler(DragDrop.DragOverEvent, (object? _, DragEventArgs e) => e.DragEffects = DragDropEffects.Copy);
            zone.AddHandler(DragDrop.DragLeaveEvent, (object? _, DragEventArgs _2) => SetDropTargeted(dlg, zone, false));
            zone.AddHandler(DragDrop.DropEvent, (object? _, DragEventArgs e) =>
            {
                e.DragEffects = DragDropEffects.Copy;
                SetDropTargeted(dlg, zone, false);
                AcceptDrop(e.DataTransfer.TryGetFiles(), kind);
            });
            StyleDropZone(zone, false);
            DragDrop.SetAllowDrop(zone, true);
            panel.Children.Add(zone);
        }

        // 失败或密钥拒绝提示
        if (kind == ImportKind.Keys && keysRejected && !importBusy)
            panel.Children.Add(new TextBlock { Text = T("welcome.keys.unusable"), FontSize = 13,
                Foreground = Brush.Parse("#E55"), TextWrapping = TextWrapping.Wrap,
                Margin = new Thickness(0, 12, 0, 0) });
        if (importNotice.Length > 0 && !importBusy)
            panel.Children.Add(new TextBlock { Text = importNotice, FontSize = 13, Foreground = Brush.Parse("#FFC857"), TextWrapping = TextWrapping.Wrap,
                Margin = new Thickness(0, 12, 0, 0) });
        if (importError.Length > 0)
        {
            panel.Children.Add(new TextBlock { Text = importError, FontSize = 13,
                Foreground = Brush.Parse("#E55"), TextWrapping = TextWrapping.Wrap,
                Margin = new Thickness(0, 12, 0, 0) });
            var copyError = CopyReportButton(null, ["import", "keys", "setup"], () => importError);
            copyError.Margin = new Thickness(0, 10, 0, 0); copyError.HorizontalAlignment = HorizontalAlignment.Left;
            panel.Children.Add(copyError);
            panel.Children.Add(ReportHintText());
            if (LibraryDrivePicker() is { } drives) panel.Children.Add(drives);   // 游戏库盘格式不对：列出能放的盘，点了就建（v0.3.1）
        }
        // 游戏库没连上（也没在连）：给两条路——按原位置重试、换一个文件夹（换了会记住）
        if (!libraryBusy && !importBusy && (connectedFolder is null || libraryId is null))
        {
            var fix = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 8, Margin = new Thickness(0, 10, 0, 0) };
            var change = Action("welcome.sheet.libraryChange", () => BeginPicker(ChangeLibraryAsync));
            AutomationId(change, "import.library.change");
            if (libraryFailCode != LibraryChooseDrive)   // 选盘时「重试」就是不选直接建在缺省位置，只留「换一个文件夹」（自己挑文件夹）
            {
                var retry = Action("welcome.sheet.libraryRetry", () => EnsureLibrary(() => { }));
                AutomationId(retry, "import.library.retry");
                fix.Children.Add(retry);
            }
            fix.Children.Add(change);
            panel.Children.Add(fix);
        }

        var footer = new StackPanel { Orientation = Orientation.Horizontal,
            HorizontalAlignment = HorizontalAlignment.Right, Margin = new Thickness(0, 16, 0, 0), Spacing = 8 };
        if (importBusy)
        {
            var cancel = Action("welcome.tool.cancel", () => CancelJob(JobKind.Import), !false);
            footer.Children.Add(cancel);
        }
        else
        {
            var close = Action("welcome.sheet.cancel", CloseImportDialog);
            footer.Children.Add(close);
        }
        panel.Children.Add(footer);
        body.Children.Add(Card(panel, 28));
    }

    private static void StyleDropZone(Border zone, bool targeted)
    {
        zone.Background = targeted ? Brush.Parse("#12FFFFFF") : Brush.Parse("#19191C");
        zone.BorderBrush = targeted ? Accent : Brush.Parse("#30FFFFFF");
        zone.BorderThickness = new Thickness(targeted ? 1.5 : 1);
    }

    private void SetDropTargeted(ImportDialogState dlg, Border zone, bool targeted)
    {
        dlg.Targeted = targeted;
        StyleDropZone(zone, targeted);
        if (!targeted && renderDeferred) { renderDeferred = false; Render(); }
    }

    private void AcceptDrop(IEnumerable<IStorageItem>? items, ImportKind kind)
    {
        // 文件夹也要收（整理好的游戏文件夹、解包好的游戏），密钥只收文件；认不认识这些内容由作业层判
        var paths = (items ?? []).Where(i => i.Path.IsFile && (kind == ImportKind.Games || i is IStorageFile))
            .Select(LocalPath).ToArray();
        if (paths.Length == 0) { importError = T("welcome.sheet.dropUnreadable"); Render(); return; }
        AcceptImport(paths, kind);
    }

    private Control BuildDropZoneContent(ImportKind kind, Func<string, string> S, Func<string, string> C)
    {
        var inner = new StackPanel { Spacing = 12, VerticalAlignment = VerticalAlignment.Center,
            HorizontalAlignment = HorizontalAlignment.Center };
        var icon = new TextBlock
        {
            Text = kind == ImportKind.Keys ? "🗝" : "📦", FontSize = 34,
            HorizontalAlignment = HorizontalAlignment.Center
        };
        inner.Children.Add(icon);
        inner.Children.Add(new TextBlock { Text = S("drop"), FontSize = 18, FontWeight = FontWeight.Bold,
            Foreground = Ink, HorizontalAlignment = HorizontalAlignment.Center });
        inner.Children.Add(new TextBlock { Text = C("or"), FontSize = 12.5, Foreground = Brush.Parse("#A8A6A1"),
            HorizontalAlignment = HorizontalAlignment.Center });
        Button Pick(string text, bool primary, Func<Task> open)
        {
            var b = new Button
            {
                Content = text, Background = primary ? Accent : Brush.Parse("#29292D"), Foreground = primary ? Canvas : Ink,
                Padding = new Thickness(20, 9), CornerRadius = new CornerRadius(20),
                FontSize = 14, FontWeight = FontWeight.SemiBold, HorizontalAlignment = HorizontalAlignment.Center
            };
            b.Click += (_, _) => BeginPicker(open);
            return b;
        }
        if (kind == ImportKind.Keys)
            inner.Children.Add(Pick(S("browse"), true, () => BrowseImportAsync(kind)));
        else
        {
            // #611：文件和文件夹各一个按钮、各弹各的窗口（Windows 的系统窗口不能同时选文件和文件夹）。
            //   原先一个按钮先弹文件窗口、再无条件弹文件夹窗口，取消文件窗口也会接着弹文件夹窗口
            var row = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 10, HorizontalAlignment = HorizontalAlignment.Center };
            row.Children.Add(Pick(T("library.import_files"), true, () => BrowseImportAsync(kind)));
            row.Children.Add(Pick(T("library.import_folder"), false, () => BrowseImportAsync(kind, folder: true)));
            inner.Children.Add(row);
        }
        return inner;
    }

    private void CloseImportDialog()
    {
        importDialog = null; importError = ""; importNotice = ""; keysRejected = false;
        pendingImportPaths = [];
        Render();
    }

    // ---- import job state ----
    private string importJobName = "", importJobMessage = "", importError = "";

    /// 选择器认的游戏文件后缀：与后端 pack/jobs/library.py SOURCE_SUFFIXES 一致（#611：原先漏了 Switch 2 的 .nup，拖进来认得、选择器里看不到）
    private static readonly string[] GameFilePatterns = ["*.nsp", "*.xci", "*.nsz", "*.xcz", "*.nup"];

    private async Task BrowseImportAsync(ImportKind kind, bool folder = false)
    {
        if (kind == ImportKind.Keys)
        {
            var files = await StorageProvider.OpenFilePickerAsync(new FilePickerOpenOptions
            {
                Title = T("welcome.step.keys.panel"), AllowMultiple = false,
                FileTypeFilter = [new FilePickerFileType(T("library.import_keys")) { Patterns = ["prod.keys", "*.keys"] }]
            });
            if (files.Count == 0) return;
            AcceptImport([LocalPath(files[0])], ImportKind.Keys);
        }
        else if (folder)
        {
            var folders = await StorageProvider.OpenFolderPickerAsync(new FolderPickerOpenOptions
                { Title = T("library.import_folder"), AllowMultiple = true });
            if (folders.Count == 0) return;   // 取消就是取消
            AcceptImport(folders.Select(LocalPath).ToArray(), ImportKind.Games);
        }
        else
        {
            var files = await StorageProvider.OpenFilePickerAsync(new FilePickerOpenOptions
            {
                Title = T("library.import_files"), AllowMultiple = true,
                FileTypeFilter = [new FilePickerFileType(T("library.import_files")) { Patterns = GameFilePatterns }]
            });
            if (files.Count == 0) return;     // 取消就是取消，不再接着弹文件夹窗口
            AcceptImport(files.Select(LocalPath).ToArray(), ImportKind.Games);
        }
    }

    private void AcceptImport(string[] paths, ImportKind kind)
    {
        if (importBusy) return;
        // 只有真的在建库 / 连库时才说「有任务在进行」；没连上就说没连上的真实原因（下面有「重试 / 换个位置」），v0.2.8 热修：
        //   原先没连上一律报 dropBusy，缺省库建不起来的原因被盖掉，玩家一直卡在「还有任务在进行」
        if (libraryBusy) { importError = T("welcome.sheet.dropBusy"); Render(); return; }
        if (connectedFolder is null || libraryId is null) { importError = libraryFailure.Length > 0 ? libraryFailure : LibraryFailed(libraryFolder, ""); Render(); return; }
        if (kind == ImportKind.Keys)
            _ = RunImportKeysAsync(paths[0]);
        else
            _ = RunImportGamesAsync(paths);
    }

    private async Task RunImportKeysAsync(string keyPath)
    {
        if (importBusy || connectedFolder is null || libraryId is null) return;
        var front = BeginJob(JobKind.Import); importError = ""; importJobName = Path.GetFileName(keyPath); importJobMessage = "";
        keysRejected = false; Render();
        try
        {
            var result = await LibraryJobClient.RunAsync(paths, privateRoot, connectedFolder, libraryId,
                "keys", [keyPath], front.Token, jobId: front.Next());
            DisplayJob(result);
            if (!result.Report.Succeeded) { importError = result.Report.Message; return; }
            // 放好密钥后重查 catalog，接着导入悬挂的游戏
            var listing = await LibraryJobClient.RunAsync(paths, privateRoot, connectedFolder, libraryId,
                "catalog", null, front.Token, jobId: front.Next(), startup: TakeStartupCatalog());
            if (listing.Report.Succeeded)
            { catalog = LibraryCatalog.Parse(listing.Report.Result); ClearCovers(); }
            importDialog = null;
            if (pendingImportPaths.Length > 0)
            {
                var pending = pendingImportPaths; pendingImportPaths = [];
                EndJob(front);   // 接着导入悬挂的游戏是另一个导入作业
                _ = RunImportGamesAsync(pending);
                return;
            }
        }
        catch (OperationCanceledException) { importError = ""; }
        catch (LibraryProtocolException error) { importError = error.Message; }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or ArgumentException or
            InvalidOperationException or System.ComponentModel.Win32Exception)
        { importError = error.Message; }
        finally { EndJob(front); Render(); }
    }

    private async Task RunImportGamesAsync(string[] filePaths)
    {
        if (importBusy || connectedFolder is null || libraryId is null) return;
        var front = BeginJob(JobKind.Import); importError = ""; importNotice = ""; importJobName = Path.GetFileName(filePaths[0]); importJobMessage = "";
        keysRejected = false; Render();
        // 导入前库里还没有可见的游戏 = 第一次用：导入后欢迎页接着带这一款出包；库里已有游戏时不进欢迎页（同 Mac selectImportedGame 的 wasEmpty）
        //   #2390：玩家点了顶栏品牌名 / 「使用指南」回到欢迎页（welcomeHome）时，库里已有游戏也在走欢迎页三步：这时导入的这一款同样要记成欢迎页那一款，
        //   否则第 2 步「添加你的游戏」永远不打勾、第 3 步的放密钥按钮也不出来（原先每款都「无声回到第 2 步」，新导入和重复导入都一样）
        var wasEmpty = ImportOutcome.InWelcomeFlow(catalog, welcomeHome);
        try
        {
            var result = await LibraryJobClient.RunAsync(paths, privateRoot, connectedFolder, libraryId,
                "import", filePaths, front.Token, partialResults: true, jobId: front.Next());
            DisplayJob(result);
            if (!result.Report.Succeeded)
            {
                // 检查错误码
                var code = GetDiagCode(result);
                var route = ImportFailureRoute.For(code, catalog?.KeysReady == true);
                if (route == ImportFailureRoute.ImportKeys)
                {
                    // 记下待导入文件，打开放密钥弹窗
                    pendingImportPaths = filePaths;
                    importDialog = new ImportDialogState(ImportKind.Keys);
                    importError = "";
                }
                else if (route == ImportFailureRoute.ReplaceKeys)
                {
                    // 密钥在但版本不足：留选择，提示换一份
                    pendingImportPaths = filePaths; keysRejected = true;
                    importDialog = new ImportDialogState(ImportKind.Keys);
                    importError = "";
                }
                else { importError = result.Report.Message; }
                return;
            }
            // 成功：重查目录，更新欢迎页状态
            var listing = await LibraryJobClient.RunAsync(paths, privateRoot, connectedFolder, libraryId,
                "catalog", null, front.Token, jobId: front.Next(), startup: TakeStartupCatalog());
            // #2390：重查目录没成，原先照样「成功自动关」、欢迎页原地不动；现在把原因写在弹窗里
            if (!listing.Report.Succeeded) { importError = listing.Report.Message; return; }
            {
                var listed = catalog = LibraryCatalog.Parse(listing.Report.Result); ClearCovers();
                // #2390：导入回成功、可一款可见的游戏都没加进来（没有游戏号 / 导入的那款在库里是隐藏的），也没有认不出的、只缺本体的：
                //   原先「成功自动关」，玩家看到点了添加游戏就回到主界面、什么也没发生；现在写明、不关窗
                if (ImportOutcome.NothingAdded(result.Report.Result, listed.Games)) { importError = T("import.nothingAdded"); return; }
                // 选中的是这次导入的那一款（玩家反馈：Windows 添加游戏后总跳到上一款的出包页——原先欢迎页取目录里排第一的可见游戏、
                //   记过一款后就不再换，「一键出包」带去的是上一款）。同 Mac：选中新导入的；只有导入前是空库才进欢迎页
                var (selected, welcome) = ImportOutcome.AfterImport(result.Report.Result, listed.Games, wasEmpty);
                if (selected is not null) { selectedGame = selected; welcomeGameId = welcome; }
            }
            pendingImportPaths = [];
            // 批量出包（v0.2.4）：一次放进多款 → 列成清单连续出包，认不出的也列上、写原因
            var ids = ImportOutcome.GameIds(result.Report.Result);
            var failed = ImportOutcome.Failed(result.Report.Result);
            if (ids.Count > 1) { importDialog = null; OpenBatch(ids, failed); return; }
            if (failed.Count > 0)
            {
                // 逐来源模式下认不出的不让整个作业失败：一款都没进来且是「密钥版本不足」照旧引导换密钥；其余在弹窗里逐份说原因
                if (ids.Count == 0 && ImportFailureRoute.For(failed[0].Code, catalog?.KeysReady == true) == ImportFailureRoute.ReplaceKeys)
                {
                    pendingImportPaths = filePaths; keysRejected = true;
                    importDialog = new ImportDialogState(ImportKind.Keys);
                    return;
                }
                importError = string.Join("\n", failed.Select(f => f.FileName + "：" + B(f.Reason)));
                return;
            }
            // #797：只放了更新 / DLC、库里也没有本体：不自动关，当场说缺本体（原先要到出包「检查游戏输入」才报）
            var noBase = ImportOutcome.MissingBase(result.Report.Result);
            if (noBase.Count > 0)
            {
                importNotice = string.Join("\n", noBase.Select(id => T("import.noBase").Replace("{0}", catalog?.Games.FirstOrDefault(g => string.Equals(g.Id, id, StringComparison.OrdinalIgnoreCase))?.Name ?? id)));
                return;
            }
            importDialog = null;   // 成功自动关
        }
        catch (OperationCanceledException) { importError = ""; }
        catch (LibraryProtocolException error) { importError = error.Message; }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or ArgumentException or
            InvalidOperationException or System.ComponentModel.Win32Exception)
        { importError = error.Message; }
        finally { EndJob(front); Render(); }
    }

    private static string? GetDiagCode(LibraryJobOutput job) => DiagnosticCode(job.Report.Diagnostics);

    private static string? DiagnosticCode(System.Text.Json.JsonElement diagnostics) => LibraryJobResult.FailureCodeOf(diagnostics);
}
