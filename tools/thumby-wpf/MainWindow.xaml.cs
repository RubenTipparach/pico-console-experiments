using System.IO;
using System.Windows;
using System.Windows.Threading;
using Microsoft.Win32;

namespace ThumbyUploader;

/// <summary>
/// One window: what is plugged in, the Thumby games the site publishes, and
/// a log. Pick a game (or drop a .uf2 on the window) and it is downloaded,
/// checked, and copied on; a Thumby running a game is restarted into its
/// boot ROM first, so the only button a player presses is this one.
/// </summary>
public partial class MainWindow : Window
{
    private readonly DispatcherTimer _poll = new() { Interval = TimeSpan.FromSeconds(1) };
    private bool _busy;
    private static readonly string SettingsPath = Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "ThumbyUploader", "site.txt");

    public MainWindow()
    {
        InitializeComponent();
        SiteBox.Text = File.Exists(SettingsPath) ? File.ReadAllText(SettingsPath).Trim() : Catalog.DefaultSite;
        _poll.Tick += (_, _) => RefreshDevice();
        _poll.Start();
        RefreshDevice();
        Loaded += async (_, _) => await LoadCatalogAsync();
    }

    private void Say(string line)
    {
        Log.AppendText(line + Environment.NewLine);
        Log.ScrollToEnd();
    }

    private string Site()
    {
        var site = Catalog.Normalise(SiteBox.Text);
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(SettingsPath)!);
            File.WriteAllText(SettingsPath, site);
        }
        catch (IOException) { /* not remembering it is fine */ }
        return site;
    }

    private void RefreshDevice()
    {
        var drive = Thumby.FindBootDrive();
        var port = drive == null ? Thumby.FindRunningPort() : null;
        RestartButton.Visibility = port != null && !_busy ? Visibility.Visible : Visibility.Collapsed;
        Status.Text = drive != null ? $"Bootloader drive at {drive}."
            : port != null ? $"A Thumby game is running on {port}. Flashing restarts it into the bootloader."
            : "No Thumby. Plug it in. If it runs stock firmware, switch it off, hold down on the d-pad, and switch it on.";
    }

    private async Task LoadCatalogAsync()
    {
        var site = Site();
        Say($"reading {site}");
        try
        {
            var games = await Catalog.FetchAsync(site);
            Games.ItemsSource = games;
            if (games.Count > 0) Games.SelectedIndex = 0;
            Say(games.Count == 0 ? "the site publishes no Thumby games yet" : $"{games.Count} Thumby game(s)");
        }
        catch (Exception e)
        {
            Say($"could not read the site: {e.Message}");
        }
    }

    private async void OnRefresh(object sender, RoutedEventArgs e) => await LoadCatalogAsync();

    private void OnRestart(object sender, RoutedEventArgs e)
    {
        var port = Thumby.FindRunningPort();
        if (port == null) return;
        try
        {
            Thumby.RebootToBootloader(port);
            Say($"asked the Thumby on {port} to restart into its bootloader");
        }
        catch (Exception error)
        {
            Say($"restart failed: {error.Message}");
        }
    }

    private async void OnFlashSelected(object sender, RoutedEventArgs e)
    {
        if (_busy || Games.SelectedItem is not ThumbyGame game) return;
        if (MessageBox.Show(this, $"Put {game.Title} on the Thumby? This replaces whatever it runs now, " +
                                  "including its stock firmware.", "Thumby Uploader",
                MessageBoxButton.OKCancel) != MessageBoxResult.OK) return;
        _busy = true;
        try
        {
            Say($"downloading {game.Title}");
            var bytes = await Catalog.DownloadAsync(Site(), game);
            await FlashAsync(game.Title, bytes);
        }
        catch (Exception error)
        {
            Say($"failed: {error.Message}");
        }
        finally
        {
            _busy = false;
        }
    }

    private async void OnFlashFile(object sender, RoutedEventArgs e)
    {
        var dialog = new OpenFileDialog { Filter = "UF2 images (*.uf2)|*.uf2|All files|*.*" };
        if (dialog.ShowDialog(this) == true) await FlashPathAsync(dialog.FileName);
    }

    private async void OnDrop(object sender, DragEventArgs e)
    {
        if (e.Data.GetData(DataFormats.FileDrop) is string[] { Length: > 0 } files) await FlashPathAsync(files[0]);
    }

    private async Task FlashPathAsync(string path)
    {
        if (_busy) return;
        _busy = true;
        try
        {
            await FlashAsync(Path.GetFileName(path), await File.ReadAllBytesAsync(path));
        }
        catch (Exception error)
        {
            Say($"failed: {error.Message}");
        }
        finally
        {
            _busy = false;
        }
    }

    private async Task FlashAsync(string name, byte[] image)
    {
        var problem = Uf2Check.Problem(image);
        if (problem != null)
        {
            Say($"{name} cannot go on a Thumby: {problem}");
            return;
        }
        var drive = Thumby.FindBootDrive();
        if (drive == null)
        {
            var port = Thumby.FindRunningPort();
            if (port != null)
            {
                Say($"restarting the Thumby on {port} into its bootloader");
                Thumby.RebootToBootloader(port);
            }
            else
            {
                Say("waiting for a Thumby in its bootloader (hold down on the d-pad while switching on)");
            }
            var waited = 0;
            while ((drive = Thumby.FindBootDrive()) == null && waited < 60)
            {
                await Task.Delay(1000);
                waited++;
            }
            if (drive == null)
            {
                Say("no bootloader drive appeared");
                return;
            }
        }
        Say($"copying {name} ({image.Length / 2 / 1024} KB of flash) to {drive}");
        var progress = new Progress<int>(p => Progress.Value = p);
        await Task.Run(() => Thumby.CopyToBootDrive(image, drive, progress));
        Say($"done: {name} is on the Thumby");
        RefreshDevice();
    }
}
