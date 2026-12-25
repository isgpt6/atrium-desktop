using System.Collections.ObjectModel;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;

namespace Atrium.Settings;

// The "Desktop" module: the Hide-desktop switch and the whitelist of files, folders and apps that
// stay visible on the desktop while it is hidden. The whitelist is CurrentSettings.DesktopWhitelist
// (paths), shown here in a reorderable list (the same card as File Stacks).
public sealed partial class MainWindow
{
    private ObservableCollection<StackItemVm>? _desktopVms;
    private StackItemsGroup? _desktopGroup;

    private void InitDesktopPage()
    {
        _desktopVms = [];
        _desktopGroup = new StackItemsGroup
        {
            TitleText = { Text = Loc.T("Keep on the desktop") },
        };
        _desktopGroup.AddButton.Content = Loc.T("Add files…");
        _desktopGroup.EmptyTitleText.Text = Loc.T("Nothing kept yet");
        _desktopGroup.EmptyNoteText.Text = Loc.T("Add the apps, files or folders that stay on the desktop while it is hidden.");
        AutomationProperties.SetName(_desktopGroup.ItemsList, Loc.T("Keep on the desktop"));

        // A drop-down for the other two kinds: a folder, or an app (shortcut / program).
        var more = new MenuFlyout();
        var folder = new MenuFlyoutItem { Text = Loc.T("Add folder…") };
        folder.Click += (_, _) => PickDesktopFolder();
        var app = new MenuFlyoutItem { Text = Loc.T("Add app…") };
        app.Click += (_, _) => PickDesktopApp();
        more.Items.Add(folder);
        more.Items.Add(app);
        _desktopGroup.ExtraButtonHost.Content = new DropDownButton { Content = Loc.T("More"), Flyout = more };
        _desktopGroup.ExtraButtonHost.Visibility = Visibility.Visible;

        _desktopGroup.ItemsList.ItemsSource = _desktopVms;
        _desktopGroup.AddClicked += (_, _) => PickDesktopFiles();
        DesktopWhitelistBlock.Children.Add(_desktopGroup);
    }

    private void LoadDesktopWhitelist()
    {
        if (_desktopVms == null)
            return;
        var items = CurrentSettings.DesktopWhitelist;
        if (_desktopVms.Select(v => v.FullPath).SequenceEqual(items))
            return;
        _desktopVms.Clear();
        foreach (string path in items)
        {
            bool folder = IsDesktopFolder(path);
            string name = DesktopItemName(path, folder);
            var vm = new StackItemVm(path, name.Length > 0 ? name : path, !folder, MoveDesktopItem, RemoveDesktopItem);
            _desktopVms.Add(vm);
        }
        RefreshDesktopList();
    }

    private void RefreshDesktopList()
    {
        if (_desktopGroup == null || _desktopVms == null)
            return;
        for (int i = 0; i < _desktopVms.Count; i++)
            _desktopVms[i].SetPosition(i, _desktopVms.Count);
        bool empty = _desktopVms.Count == 0;
        _desktopGroup.EmptyPanel.Visibility = empty ? Visibility.Visible : Visibility.Collapsed;
        _desktopGroup.ItemsList.Visibility = empty ? Visibility.Collapsed : Visibility.Visible;
    }

    private void SyncDesktopList()
    {
        var items = CurrentSettings.DesktopWhitelist;
        items.Clear();
        if (_desktopVms != null)
        {
            foreach (var vm in _desktopVms)
                items.Add(vm.FullPath);
        }
        RefreshDesktopList();
        Changed();
    }

    private void MoveDesktopItem(StackItemVm vm, int delta)
    {
        if (_desktopVms == null)
            return;
        int index = _desktopVms.IndexOf(vm), to = index + delta;
        if (index < 0 || to < 0 || to >= _desktopVms.Count)
            return;
        _desktopVms.Move(index, to);
        SyncDesktopList();
    }

    private void RemoveDesktopItem(StackItemVm vm)
    {
        if (_desktopVms == null)
            return;
        _desktopVms.Remove(vm);
        SyncDesktopList();
    }

    private void AddDesktopPaths(string[] paths)
    {
        if (_desktopVms == null || paths.Length == 0)
            return;
        foreach (string path in paths)
        {
            if (string.IsNullOrWhiteSpace(path) || _desktopVms.Any(v => string.Equals(v.FullPath, path, StringComparison.OrdinalIgnoreCase)))
                continue;
            bool folder = IsDesktopFolder(path);
            string name = DesktopItemName(path, folder);
            _desktopVms.Add(new StackItemVm(path, name.Length > 0 ? name : path, !folder, MoveDesktopItem, RemoveDesktopItem));
        }
        SyncDesktopList();
    }

    private void PickDesktopFiles()
    {
        nint hwnd = WinRT.Interop.WindowNative.GetWindowHandle(this);
        string[] picked = NativeFileDialog.PickFiles(hwnd, Loc.T("Files"), App.LogCrash);
        if (picked.Length > 0 && !_session.Closed)
        {
            AddDesktopPaths(picked);
        }
    }

    private void PickDesktopFolder()
    {
        nint hwnd = WinRT.Interop.WindowNative.GetWindowHandle(this);
        string? folder = NativeFileDialog.PickFolder(hwnd, App.LogCrash);
        if (folder != null && !_session.Closed)
        {
            AddDesktopPaths([folder]);
        }
    }

    private void PickDesktopApp()
    {
        nint hwnd = WinRT.Interop.WindowNative.GetWindowHandle(this);
        string? app = NativeFileDialog.PickProgram(hwnd, Loc.T("Apps"), App.LogCrash);
        if (app != null && !_session.Closed)
        {
            AddDesktopPaths([app]);
        }
    }

    private static bool IsDesktopFolder(string path)
    {
        try
        {
            return Directory.Exists(path);
        }
        catch
        {
            return false;
        }
    }

    private static string DesktopItemName(string path, bool folder)
    {
        try
        {
            string name = Path.GetFileNameWithoutExtension(path);
            if (folder && name.Length == 0)
            {
                name = new DirectoryInfo(path).Name;
            }
            return name;
        }
        catch
        {
            return path;
        }
    }
}
