/**
 * Модель профилей и статистики RSE. Запуск Win32 и измерения не зависят
 * от XAML или наличия установленного Python.
 */
#pragma once
#include <filesystem>
#include <chrono>
#include <string>
#include <array>
#include <vector>
#include <windows.h>
#include "analysis.hpp"
#include "app_paths.hpp"
#include "profile_store.hpp"
#include "display_modes.hpp"
#include "network.hpp"
#include "camera.hpp"
#include "window_enhance.hpp"
#include "fps_overlay.hpp"
#include "bindings.hpp"
#include "visual_settings.hpp"

/// Настройки одного локального клиента и его доступных оптимизаций.
struct Game : rse::VisualSettings {
    /// Создаёт профиль по идентификатору движка и выбирает исходный путь вывода.
    Game(std::wstring key,std::wstring title,std::wstring renderer,std::wstring cover,int limit=30)
        : id(std::move(key)),name(std::move(title)),api(std::move(renderer)),image(std::move(cover)),fps(limit) {
        windowFilter=!layer();
        manual=*this;
    }
    rse::Quality quality=rse::Quality::Custom;
    rse::VisualSettings manual;
    std::wstring id, name, api, image;
    std::wstring coverFile,bannerFile,artStory;
    int fps=30;
    int defaultFps=fps;
    std::vector<rse::Layout> layouts{rse::defaults(id)};
    size_t current{};
    /// Возвращает активную схему для редактирования или запуска.
    rse::Layout& layout() { return layouts.at(current); }
    const rse::Layout& layout() const { return layouts.at(current); }
    /// Управление камерой реализовано движком шутера.
    bool shooter() const { return id==L"doom" || id==L"ut99" || id.starts_with(L"quake"); }
    /// Игра получает библиотеку вывода RSE и ведёт журнал кадров.
    bool layer() const { return id==L"generals" || id==L"zero" || id==L"emperor" || id==L"quake3"; }
    // Встроенный профиль остаётся шаблоном, пока пользователь не добавил файлы.
    bool available=true;
    bool optimize=true;
    bool trace=true;
    // Состояние просмотра хранится по именам записей, без абсолютных путей и индексов.
    std::wstring displayFormat, comparisonPair, recordingName;
    int comparisonPosition=-1;
    bool fullPeriod=false;
    int resolution{}, aspect{}; // Индексы ранних профилей 1.0.
    bool showFps{};
    int engineQuality{};
    rse::Extent displaySize{};
    rse::ScreenMode screenMode=rse::ScreenMode::Automatic;
    /// Проверяет наличие адаптера одиночного GoldSrc, исключая другие приложения Steam.
    bool studioAvailable() const {
        if(steamId)return steamId==70;
        std::error_code ec;
        return !_wcsicmp(executable.filename().c_str(),L"hl.exe") &&
            std::filesystem::is_regular_file(executable.parent_path()/L"valve/liblist.gam",ec);
    }
    /// Разрешает захват окна, когда игра не запрашивает эксклюзивный вывод.
    bool captureFrames() const {return quality!=rse::Quality::Textures && enhance && windowFilter && screenMode!=rse::ScreenMode::Fullscreen;}
    /// Сохраняет прежний автоматический режим для портативных движков.
    bool fullscreen(rse::Extent size) const {
        auto desktop=rse::desktopSize();
        return screenMode==rse::ScreenMode::Fullscreen || (screenMode==rse::ScreenMode::Automatic &&
            size.width==desktop.width && size.height==desktop.height);
    }
    /// Выбирает изолированный пакет моделей только для поддерживаемых движков.
    bool meshSupport() const { return id==L"quake3" || id==L"quake2"; }
    rse::net::Profile network{};
    /// Общий шейдер доступен через захват окна или два встроенных пути RSE.
    bool neuralPass() const { return windowFilter || id==L"quake3" || id==L"emperor"; }
    // Для Steam хранится каталог установки, для остальных игр — сам EXE.
    std::filesystem::path executable{};
    unsigned steamId{};
    unsigned gogId{};
    bool officialModels{}; // Запрос пакета независим от профиля экранных эффектов.
    int modelQuality{}; // Отдельный от экранных эффектов режим локальной копии.
    // Стабильный идентификатор каталога локальных снимков, включая старые галереи.
    std::wstring galleryId;
    /// Ключ карточки сохраняется при сортировке и перенумерации локальных игр.
    std::wstring selectionKey() const {
        if(steamId) return L"steam-"+std::to_wstring(steamId);
        return external()?L"local-"+galleryId:id;
    }
    /// У пользовательских игр нет встроенного адаптера движка.
    /// Режимы локальных копий, чьи модели подготавливает RSESkin.
    bool localModels() const {
        return id==L"emperor" || id==L"ut99" || id==L"generals" || id==L"zero";
    }
    /// Для этих движков качество сетки следует за графическим профилем.
    bool modelPreset() const {
        return localModels() || steamId==280 || steamId==220 || steamId==4500 || steamId==2229890;
    }
    bool external() const { return !executable.empty(); }
    /// Возвращает реальный размер клиентской области для текущего экрана.
    rse::Extent viewport() const;
};

/// Управляет игровыми профилями и отслеживает один дочерний процесс.
class GameLibrary {
    rse::Camera camera;
    HANDLE process{};
    ULONGLONG launchDeadline{};
    bool steamStarted{};
    bool originalMesh{};
    void endSession();
    bool findGameWindow();
    void start(unsigned index,const std::filesystem::path& exe,const std::wstring& args,wchar_t* env,bool original=false);
public:
    const rse::AppPaths paths;
    std::filesystem::path base;
private:
    rse::ProfileStore store;
    mutable bool legacy=false;
    bool damaged=false,blocked=false;
    struct Defaults {};
    GameLibrary(std::filesystem::path directory,Defaults);
    void loadDocument(const std::string& bytes);
    std::string document() const;
    void adopt(GameLibrary& source);
public:
    std::wstring profileNotice;
    /// Возвращает список копий текущего каталога, начиная с последней.
    std::vector<std::wstring> backups() const { return store.list(); }
    /// Сохраняет отдельную копию настроек без файлов игр и сохранений.
    void backupProfiles() const;
    /// Проверяет копию, резервирует текущее состояние и применяет профили.
    void restoreProfiles(const std::wstring& name);
    std::vector<Game> games;
    rse::WindowEnhancer output;
    rse::FpsOverlay fpsOverlay;
    int active=-1;
    std::uintmax_t sessionLogOffset{};
    static constexpr int minPane=208, maxPane=480;
    int paneWidth=248;
    unsigned librarySort{};
    unsigned librarySources{7},importSources{7},importSort{2};
    std::wstring lastGame;
    bool autoUpdate=true;
    std::wstring language=L"auto";
    int theme{}, windowMode{}, refreshRate{}, comparisonMode{}, previewCache{};
    bool showCovers=true;
    /// Возвращает период обновления статистики независимо от игрового таймера.
    std::chrono::milliseconds statisticsInterval() const {
        return std::chrono::milliseconds(refreshRate==1?250:refreshRate==2?2000:750);
    }
    /// Пустой путь выбирает каталог приложения. Тесты используют изолированную библиотеку.
    explicit GameLibrary(std::filesystem::path directory={});
    /// Добавляет локальный EXE либо возвращает индекс уже добавленного файла.
    unsigned addGame(const std::filesystem::path& path,bool restoring=false,unsigned steamId=0);
    /// Удаляет только профиль из списка. Сохраняет изменения с откатом при ошибке.
    void removeGame(unsigned index);
    /// Привязывает локальный профиль к новому EXE либо ищет прежний App ID в Steam.
    /// При ошибке записи возвращает прежний путь, не перемещая игровые файлы.
    void relocate(unsigned index,const std::filesystem::path& path={},const std::filesystem::path& steamRoot={});
    /// Проверяет наличие файла или папки выбранной игры без запуска.
    bool installed(unsigned index) const;
    /// Создаёт локальный отчёт без путей, имени пользователя и сетевых адресов.
    std::filesystem::path diagnostics(unsigned index) const;
    std::wstring sessionMode;
    bool sessionCapture=false;
    ~GameLibrary();
    GameLibrary(const GameLibrary&)=delete;
    GameLibrary& operator=(const GameLibrary&)=delete;
    /// Сохраняет пользовательские настройки рядом с игровой библиотекой.
    void save() const;
    /// Запускает подготовленную копию с локальными драйверами или сообщает об ошибке.
    void run(unsigned index,bool showcase=false,bool skipModels=false);
    /// Запускает выбранный локальный EXE без настроек и модулей RSE.
    void runOriginal(unsigned index);
    /// Возвращает true, пока выполняется запуск.
    bool running();
    /// Отправляет WM_CLOSE видимому окну активной игры, сохраняя штатный диалог выхода.
    bool requestClose();
    /// Идентификатор активной игры для проверки после диалога подтверждения.
    DWORD gamePid() const {return process?GetProcessId(process):0;}
    /// Завершает только подтверждённый процесс, если он ещё принадлежит этому сеансу.
    bool forceClose(DWORD confirmed);
    /// Постоянный каталог пар, независимый от переименования или порядка игр.
    std::filesystem::path comparisons(unsigned index) const;
    /// Возвращает локальную миниатюру игрового процесса или штатную обложку.
    std::filesystem::path artwork(unsigned index,bool banner=false) const;
    /// Заменяет локальную обложку или баннер, сохраняя копию независимо от исходного файла.
    void setArtwork(unsigned index,bool banner,const std::filesystem::path& file);
    /// Записывает переносимый профиль выбранной игры без EXE и сетевых адресов.
    void exportGame(unsigned index,const std::filesystem::path& file) const;
    /// Проверяет пакет и применяет его к установленной игре. Для локальной игры нужен выбранный пользователем EXE.
    unsigned importGame(const std::filesystem::path& file,const std::filesystem::path& exe);
    /// Путь к записи выбранного профиля.
    std::filesystem::path recording(unsigned index) const;
    /// Копирует журнал в каталог отчётов и возвращает имя файла.
    std::filesystem::path exportRecording(unsigned index) const;
};
