/**
 * Состояние главного окна. Контроллер связывает элементы WinUI с профилями
 * и показателями текущего запуска, не владеет процессом после закрытия окна.
 */
#pragma once
#include <winrt/Microsoft.UI.Xaml.h>
#include <filesystem>
#include <deque>
#include <future>
#include "preparation.hpp"
#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>
#include <vector>
#include "library.hpp"

/// Представление библиотеки локальных игр и измерений вывода.
class Dashboard {
    winrt::Microsoft::UI::Xaml::FrameworkElement root{nullptr};
    winrt::Microsoft::UI::Xaml::DispatcherTimer timer{nullptr};
    GameLibrary library;
    unsigned selected{};
    unsigned panePointer{};
    double paneOffset{};
    bool loading{}, full{};
    std::filesystem::file_time_type modified{};
    Stats cached;
    std::vector<std::filesystem::path> recordings;
    std::vector<rse::net::Adapter> interfaces;
    enum class ProfileEdit { Create, Copy, Rename, Delete };
    ProfileEdit editMode{};
    bool updatingControls{};
    void buildTable();
    void editLayout(ProfileEdit mode);
    void applyLayout();
    void controlMessage(const std::wstring& text);
    void updateDevice();
    struct UpdatePanel;
    std::shared_ptr<UpdatePanel> updates;
    void setupUpdates(winrt::Microsoft::UI::Xaml::Window const& window);
    void bindUpdates(winrt::Microsoft::UI::Xaml::FrameworkElement const& page);
    void applySettings();
    void bindSettings(winrt::Microsoft::UI::Xaml::FrameworkElement const& page);
    void setupSettings(winrt::Microsoft::UI::Xaml::Window const& window);
    struct Preview {
        std::filesystem::path folder;
        std::filesystem::file_time_type beforeTime,afterTime;
        winrt::Microsoft::UI::Xaml::Media::Imaging::BitmapImage before,after;
    };
    std::deque<Preview> previews;
    void setupStorage(winrt::Microsoft::UI::Xaml::FrameworkElement const& page);
    void setupBackups(winrt::Microsoft::UI::Xaml::FrameworkElement const& page);
    void showArtwork();
    void setupSharing(HWND owner);
    /// Связывает поиск Steam с текущей карточкой и временем жизни таймера окна.
    void setupArtworkSearch(HWND owner);
    /// Возвращает выбранное локальное изображение либо пустой путь при отмене.
    static std::filesystem::path chooseArtFile(HWND owner,bool banner);
    /// Возвращает выбранный EXE или пустой путь при отмене диалога.
    /// Выбирает локальный манифест GOG. При отмене возвращает пустой путь.
    static std::filesystem::path chooseGog(HWND owner);
    static std::filesystem::path chooseExe(HWND owner,const wchar_t* title=L"Add a game");
    void setupControls();
    void showControls();
    void setupNetwork();
    void showNetwork();
    void readNetwork();
    rse::Installation installation;
    std::shared_ptr<rse::CopyProgress> progress;
    std::future<void> preparation;
    int preparedIndex=-1;
    void inspectInstallation();
    void beginPreparation();
    void pollPreparation();
    void setupLibrary(HWND owner);
    void profileMessage(const std::wstring& text,bool error=false);
    void locateGame(HWND owner);
    void setupGameList();
    void setupHome();
    void setupFilters();
    void refreshHome();
    /// Настраивает заголовок и изменение ширины панели библиотеки.
    void setupPaneResize();
    /// Ограничивает видимую ширину панели, сохраняя выбранный размер в профиле.
    void arrangePane();
    void openGame(unsigned index);
    void filterGames(bool queryOnly=false);
    void selectFirstGame();
    std::vector<std::filesystem::path> pairs;
    unsigned seenPairs{};
    bool galleryDirty=true;
    void setupGallery();
    void loadGallery();
    void displayPair();
    void wipe();
    void describeGame();
    rse::DisplayCatalog screens;
    std::vector<rse::Extent> visibleSizes;
    bool updatingScreen{};
    void setupScreen();
    void showScreen();
    void fillSizes(bool selectFirst);
    void setupGraphics();
    void showGraphics();
    void readGraphics();
    void describeGraphics();
    /// Связывает вкладки профиля и компактный выбор раздела.
    void setupProfileTabs();
    void arrange();
    void history();
    void select(unsigned index);
    void refresh();
    void save();
    /// Сохраняет состояние просмотра без чтения остальных полей формы.
    void commitProfile();
    bool geometryPending{},geometryShowcase{};
    void launch(bool showcase=false,bool prepared=false,bool skipModels=false);
public:
    /// Открывает тестовую сцену установленной игры Steam через её сохранённый профиль.
    void previewSteam(unsigned appId);
    /// Показывает обложки отфильтрованной библиотеки, сохраняя активный профиль.
    void showHome();
    /// Останавливает копирование при закрытии окна.
    ~Dashboard() { if(progress) progress->cancel=true; }
    /// Возвращает начальный размер из настроек лаунчера.
    int windowMode() const { return library.windowMode; }
    /// Загружает XAML и подключает пользовательские действия.
    void setup(winrt::Microsoft::UI::Xaml::Window const& window);
};
