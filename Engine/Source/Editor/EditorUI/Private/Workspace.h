#pragma once

#include "Docking.h"
#include "AssetView.h"
#include "LevelFiles.h"
#include "Preferences.h"

#include <AssetEditor/Definitions.h>
#include <AssetTools/Content.h>
#include <GraphEditor/Board.h>
#include <MaterialEditor/Document.h>
#include <LevelEditor/Outliner.h>
#include <LevelEditor/Project.h>
#include <LevelEditor/VisualClasses.h>
#include <Viewport/Viewport.h>

#include <array>
#include <chrono>
#include <optional>

namespace Ace::Edit
{

    enum class Action
    {
        None, Save, Undo, Redo, Play, PlayWindow, Possess, Simulate, Pause, Step, Stop, Launch, Search, Settings, Validate, Recover,
        ShowProjects, OpenHub, ShowLog, ShowContent, ShowDefaults, ShowInstance, Duplicate, Remove, NewPrefab, Place, Rename, Select,
        ActorFilter, FolderName, GroupName, FoldActor, FoldFolder, SceneRoot, ToggleHidden, ToggleLock,
        RevealAll, UnlockAll, AssetFilter, Use, SetTarget, Follow, Inspect, Property, Reset, Axis, Tool, Grid, Snap, Local,
        DetailFilter, Category, PickColor, ColorChannel, Swatch, HexColor, AcceptColor, CancelColor,
        ToggleMeshes, PickMesh, FindMesh, SelectMesh, AssignMesh, Parts, SelectPart, AddPart, AttachPart, RootPart, RemovePart,
        Focus, Camera, SplitViews, SurfaceSnap, FlySpeed, Projection, Lighting, Wire, Shot,
        SwitchDock, LeftEdge, RightEdge, BottomEdge, DockHead, ShelfToggle,
        ResetLayout, LayoutName, SaveLayout, LoadLayout, CycleLayout, FloatPane, DockPane, Reimport, OpenProject, Clear, FrameAll, AutoSave, Shadows, Bounds,
        ShowPackage, Profile, Package, RunPackage, ShowPackageFiles, ShowTools, NextPanel, ApplyPanel,
        PreferenceTab, Theme, InvertOrbit, ReverseZoom, RecoveryTime, OrbitSpeed, BindShortcut, ResetShortcut,
        ShowLevels, NewLevel, CopyLevel, SaveLevelAs, ImportLevel, OpenLevel, SwitchLevel, CloseLevel,
        SaveSwitch, KeepSwitch, CancelSwitch, SaveAll, StartupLevel, LaunchStartup, WorldSun, RotateSun, ResetWorld,
        ShowActors, ActorQuery, ActorCount, ActorSpacing, PickActor, PlaceRow,
        ShowAssets, BrowseFolder, BrowseCollection, BrowseSearch, BrowseAsset, BrowseMesh, BrowsePlace, BrowseLink, BrowseFilter,
        OpenAsset, SelectAssetTab, CloseAssetTab, AssetUndo, AssetRedo, AssetCheck, AssetSave,
        AssetViewport, AssetInspector, AssetMode, AssetFrame, AssetFront, AssetPivot, AssetBounds, AssetSlot, AssetQuery,
        AssetMip, AssetLinear, AssetSampling, AssetCompress, AssetZoom, AssetIsolate,
        AssetCompare, AssetLevel, AssetOverlay, AssetAttach, AssetDetach, AssetBind, AssetMask,
        ImportAsset, NewFolder, NewTexture, MoveAsset, ReimportAsset, TagAsset, StoreSearch, DeleteAsset, ConfirmDelete,
        AddAsset, ChooseBase, CreateAsset, NameAsset, PickVisual, PickRecord, EditCreated, DeriveClass,
        MoveCreated, DeleteCreated, ConfirmCreated, ApplyRecord,
        DefinitionBack, DefinitionUndo, DefinitionRedo, DefinitionSave, AddField, FieldName, FieldValue, RemoveField,
        AddState, StateNode, StatePort, StateName, StateEntry, RemoveState, StateFrame, StatePan,
        StateSpeed, StateStep, StateReset, LinkTest, LinkSpeed, RemoveLink,
        AIEdit, AIAssign, AIClear, AIChooseTree, AIChooseBoard, AIChooseQuery, AISetBoard, AISetQuery,
        AIOrigin, AISetOrigin, AICandidates, AISetCandidates, AIRank, AIMinimum, AIMaximum, AIMemory, AIStopDistance,
        AIPickState, AIAddState, AIRemoveState, AIName, AIParent, AISetParent, AIEarlier, AILater,
        AITest, AISetTest, AITestKey, AISetTestKey, AIValue, AITask, AISetTask, AIWrite, AISetWrite,
        AIAddLink, AITarget, AISetTarget, AIRemoveLink, AIUpLink, EndCreated,
        MatOpen, MatBack, MatSave, MatUndo, MatRedo, MatDiscard, MatCancel, MatSaveBack,
        MatMenu, MatNew, MatRename, MatBind, MatRemove, MatUnbind, MatSlot, MatShading, MatCutoff,
        MatAdd, MatDelete, MatNode, MatPort, MatPan, MatFrame, MatIsolate,
        MatValue, MatParameter, MatOverride, MatReset, EndMaterial,
        ShowClasses, NewClass, ClassFromActor, ChildClass, FilterClasses, PickClass, OpenClass, PlaceClass,
        ClassBack, ClassCancel, ClassDiscard, SaveClassAndBack, ClassParent, ClassInheritGraph,
        ClassInteraction, ClassRebuild, ClassPart, ClassOffset, ClassRecover,
        ExportRule, GraphTab, GraphInstance, GraphFilter, GraphAdd, GraphNode, GraphPort, GraphPan, GraphBreak, GraphCompile,
        GraphFrame, GraphMigrate, GraphDelete, GraphCopy, GraphPaste, GraphSelectAll, GraphDeleteVariable,
        GraphDeclare, GraphExpose, GraphName, GraphValue, GraphLiteral, GraphArg, GraphReset, GraphNote,
        GraphSaveMacro, GraphInsertMacro, GraphStep, GraphResume, GraphLocate, GraphPart, GraphAttach, GraphRoot, GraphRemovePart, GraphComponent
    };

    struct Button
    {
        Rect rect;
        Action action{};
        Id value{};
        std::string hint;
        Dock host = Dock::Main;
        Pane tab = Pane::None;

        bool PlacesActor() const
        {
            return action == Action::Inspect || action == Action::BrowseMesh
                || action == Action::PickActor || action == Action::PickClass || action == Action::PickVisual;
        }
    };

    struct PanelWindow
    {
        std::unique_ptr<App::Window> window;
        std::unique_ptr<Canvas> canvas;
        int w{}, h{};
        float scale = 1;
    };

    class Workspace
    {
    public:
        Workspace(const Project& bindings, const fs::path& base, fs::path storage, fs::path binary,
                  RHI::Device& output, void* owner = nullptr, fs::path authoring = {});
        void Draw(int width, int height, float scale);
        void Input(Render::InputFrame frame);
        void Close();
        void SaveSession();
        bool ConfirmClose();
        void Exercise();
        void ExerciseUnresolved(const fs::path& original);
        void ExerciseGraph();
        void ExerciseDocking();
        void ExerciseViews();
        void DrawPlayWindow();
        void ExercisePlay();
        void ExerciseOutliner();
        void ExerciseDetails();
        void ExerciseContent();
        void ExerciseCreation(bool reopened, bool capture);
        void ExerciseMaterials(bool reopened, bool capture);
        void ExerciseAI(bool reopened, bool capture);
        void ExercisePlacement();
        void ExerciseLevels(bool reopened);
        void ExerciseClasses(bool reopened);
        void ExercisePreferences();
        void DropFiles(const std::vector<std::wstring>& files);
        bool PanelsFocused() const;
        void ExercisePackage(const std::string& level);
        void InspectGraph();
        bool Swapped() const { return layout.Where(Pane::Scene) == Dock::Right && layout.Where(Pane::Details) == Dock::Left; }
        void Log(std::string message);
        void Execute(Action action, Id value = 0);
        const Document& Level() const { return *document; }

    private:
        friend struct CheckDriver;
        using Clock = std::chrono::steady_clock;
        const Project& project;
        fs::path root, folder, bin, scenePath, recoveryPath, configPath, hub;
        std::vector<std::string> projects;
        Reflect::Registry registry;
        std::unique_ptr<Document> document;
        struct LevelTab
        {
            std::unique_ptr<Document> doc;
            std::optional<fs::file_time_type> stamp;
            bool unresolved{}, recovery{};
        };
        struct LevelBrowser
        {
            LevelFiles files;
            std::string active, startup, pending;
            std::vector<std::string> names, tabs;
            std::map<std::string, LevelTab> inactive;
            std::optional<fs::file_time_type> stamp;
            int scroll{}, offset{};
            bool create{};
        } levels;
        void InitLevels(fs::path authoring);
        Scene::Map ReadScene(const fs::path& path) const;
        Scene::Map DefaultLevel() const;
        void OpenLevel(const std::string& name, bool create);
        void RequestLevel(std::string name, bool create = false);
        void SaveLevel();
        void SaveAll();
        void LeaveField();
        void WriteRecovery() const;
        bool PrepareClose(bool save);
        void LevelAction(Action action, Id value);
        void LevelCommit(Action action);
        void LevelCopy(const std::string& name, const Scene::Map& map);
        void DrawLevelTabs(Canvas& c);
        void DrawLevels(Canvas& c, int top, int w, int h);
        void LaunchStartup();
        std::string StartupData() const;
        RHI::Device& target;
        RHI::Device surface, secondary, preview;
        Render::Renderer renderer;
        Render::Library gallery;
        std::set<Id> knownMeshes, galleryModels;
        std::map<Id, Thumbnail> thumbnails;
        std::map<Id, Thumbnail> meshThumbnails;
        std::array<Render::Viewport, 2> views{{{800, 600}, {800, 600}}};
        struct ClassEditor
        {
            ClassLibrary library;
            std::string error, filter, previewError;
            Id selected{}, active{};
            bool browsing{}, closing{}, actorEvents{}, constructed{};
            int scroll{}, treeScroll{};
            std::unique_ptr<Document> level;
            Layout layout;
            std::array<Render::Viewport, 2> cameras{{{800, 600}, {800, 600}}};
            std::map<Id, Thumbnail> images;
            fs::path recovery;
        } classes;
        void ClassAction(Action action, Id value);
        void ClassCommit(Action action, Id value);
        void EditClass(Id id);
        void LeaveClass();
        void PublishClasses(ClassLibrary draft);
        void SaveClass();
        void ResetPreview();
        bool AllowClassAction(Action action, Id value);
        bool CloseClass();
        void DrawClassList(Canvas& c, int top, int w, int h);
        void DrawClassHeader(Canvas& c);
        void DrawClassTree(Canvas& c);
        void DrawClassShelf(Canvas& c);
        std::vector<Render::Item> ClassItems();
        void SelectClassPart(Id id);
        void RouteClass(Render::InputFrame input);
        void PreviewChildren(std::vector<Render::Item>& previewItems) const;
        Render::Stats stats;
        std::vector<Render::Item> items;
        std::vector<Detail> fields;
        std::vector<Button> buttons;
        std::deque<std::string> output;
        Layout layout;
        Preferences preferences;
        fs::path preferencesFile;
        unsigned preferencePage{};
        int shortcutScroll{};
        std::optional<std::size_t> shortcutCapture;
        std::string preferenceStatus;
        bool conflict{};
        void InitPreferences();
        void ApplyPreferences();
        void UpdatePreferences(Preferences next);
        void PreferenceAction(Action action, Id value);
        void PreferenceCommit(Action action);
        void CaptureShortcut(const App::Event& event);
        void DrawPreferences(Canvas& c, int top, int w, int h);
        void DrawLayouts(Canvas& c, int top, int w);
        void* mainWindow{};
        bool rebuildWindows{};
        std::array<PanelWindow, FloatingDocks.size()> windows;
        Dock host = Dock::Main, pointerHost = Dock::Main;
        std::string layoutName;
        std::vector<std::string> savedLayouts;
        void ListLayouts();
        void NamedLayout(Action action, Id value);
        void ApplyLayout(Layout next);
        void Float(Pane pane, std::optional<Point> screen = {});
        void DockDrop(Pane pane, Point point);
        Dock Destination(Point& point) const;
        void SyncWindows();
        void RememberWindows();
        void DrawWindows();
        void PollWindows(Render::InputFrame& input);
        void HandleInput(Render::InputFrame frame);
        void DrawGroup(Canvas& c, Dock dock, Rect area);
        void DrawContent(Canvas& c, Rect area);
        void DrawOutput(Canvas& c, Rect area);
        void DrawPanel(Canvas& c, Pane pane, Rect area, int start);
        void DrawPanelTab(Canvas& c, Rect area, Pane pane, bool active);
        void DrawGrip(Canvas& c, Rect area, Pane pane);
        void DrawDockGuide(Canvas& c);
        Pane PanelAt(Point point) const;
        struct Stage
        {
            bool shipping = true, ready = false;
            fs::path directory, log;
            std::string progress;
            void* process{};
            Clock::time_point poll{};
            ~Stage();
        } stage;
        void StartPackage();
        void PollPackage();
        void DrawPackage(Canvas& c, int top, int w, int h);
        Rect left, right, center, shelf, viewRect, physical;
        std::array<Rect, 2> viewAreas{}, viewPixels{};
        enum class ActorKind { Mesh, Camera, Light, Trigger, Volume, Prefab, Provider, Component, VisualClass };
        struct ActorOption
        {
            ActorKind type;
            Id key;
            std::string name, category;
            Icon icon;
        };
        struct ActorPalette
        {
            std::vector<ActorOption> choices;
            std::string filter;
            int count = 1, scroll{};
            float spacing = 2.5f;
            std::size_t selected{};
        } placer;
        void ActorChoice(Action action, Id value);
        void SetActorSpacing();
        void ListActorTypes();
        void DrawActorChoices(Canvas& c, int top, int w, int h);
        void StartActorPlace(std::size_t index);
        void StartClassPlace(Id id);
        void PlaceActors(const Scene::Transform& pose);
        std::vector<Render::Item> EditorItems(const Scene::World& world) const;
        struct PlacementPreview
        {
            std::vector<Render::Item> models;
            float lowest{};
            bool mesh{}, palette{};
            std::string name;
            std::vector<Scene::Component> parts;
            std::vector<Scene::Transform> offsets;
            Id prefab{}, visualClass{};
            Scene::Map source;
        };
        PlacementPreview placement;
        void ArrangeViews();
        void RenderViews();
        void ComposeViews();
        void Activate(unsigned index);
        std::optional<unsigned> CameraAt(Point point) const;
        void CycleProjection(unsigned index);
        void ChangeSpeed(bool decrease);
        void StartPlacement(Id asset, bool mesh = false);
        std::optional<Scene::Transform> DropPose(unsigned index, Point point) const;
        void PlaceAsset(Id asset, unsigned index, Point point);
        std::optional<Point> PlacementCursor() const;
        Point cursor{-1, -1}, down;
        int width{}, height{}, canvasWidth{}, canvasHeight{}, actorScroll{}, assetScroll{}, commandScroll{}, detailScroll{}, logScroll{};
        float dpi = 1;
        std::optional<Button> pressed;
        std::optional<Button> typing;
        std::string text, actorFilter, assetFilter, query, notice, status;
        std::unique_ptr<Canvas> canvas;
        bool replaceText{}, defaults{}, canvasFocus = true, additive{}, dirtyItems = true, hasRecovery{};
        bool hasPointer{}, savedError{}, navigating{};
        Clock::time_point autoAt{}, noticeUntil{};
        Id pendingRevision{}, selectedAsset{};
        std::size_t activePanel{};
        std::map<Id, Scene::Transform> startPoses;
        std::vector<std::pair<Action, std::string>> commands;
        Outliner outliner;
        std::vector<OutlineRow> outlineRows;
        bool outlineDirty = true, individual{}, toggleSelection{};
        void OutlineAction(Action action, Id value);
        void DropActor(Id id, const Button& destination);
        void ViewSelection(const Selection& ids);
        struct Inspector
        {
            std::string filter;
            std::set<std::pair<Id, std::string>> folded;
            std::optional<std::size_t> tint, mesh;
            Color rgb{};
            Id component{}, asset{};
            std::map<Key, Graph::Declaration> variables;
            bool parts{}, meshes{};
        } inspector;
        void DetailAction(Action action, Id value);
        void SetChannel(const Button& button, Point point);
        void SetHex();
        std::string HexColor() const;
        std::string MeshName(Id id) const;
        void InspectMesh(Id id, std::optional<std::size_t> field);
        int DrawColor(Canvas& c, int x, int y, int w);
        int DrawComponents(Canvas& c, int x, int y, int w, Id prefab);
        int DrawFields(Canvas& c, int x, int y, int w);

        struct Browser
        {
            fs::path directory;
            AssetTools::Content library;
            std::string location, collection, filter;
            std::vector<std::string> folders, collections, searches;
            std::map<Id, Thumbnail> images;
            std::vector<std::string> references;
            int scroll{}, treeScroll{}, linksScroll{};
            Id selected{}, confirm{};
            std::vector<AssetTab> tabs;
            bool doubleClick{};
            bool available{};
        } browser;
        AssetView assetView;
        void OpenAsset(Id id);
        void LeaveAsset();
        void CloseAsset(Id id);
        void DrawAssetTabs(Canvas& c);
        void CommitAsset(AssetTools::Content draft, Id id, bool rebuild);
        void RestoreAsset(bool redo);
        void CheckAsset(bool save);
        void AssetAction(Action action, Id value);
        void DrawAsset(Canvas& c);
        void DrawMeshSettings(Canvas& c, Rect panel);
        void DrawComparison(Canvas& c, Rect panel);
        void CompareMesh(Action action, Id value);
        bool DrawInspectorPage(Canvas& c, Rect& panel);
        void AssetButton(Canvas& c, Rect rect, Action action, Id value, const std::string& label,
                         const std::string& hint, bool active = false, bool enabled = true);
        void Browse(Action action, Id value);
        void BrowserCommit(Action action);
        void SaveLibrary(AssetTools::Content draft, Id selected, bool rebuild);
        void InspectAsset(Id id, bool reveal = false);
        std::vector<std::string> AssetReferences(Id id) const;
        void DrawBrowser(Canvas& c, int top, int w, int h);
        void DrawBrowserCard(Canvas& c, Rect rect, Id id);
        void BrowseWheel(Point point, int steps);
        const Thumbnail& ModelImage(Id id, bool mesh, bool visualClass = false);
        static Thumbnail TextureImage(const Assets::Texture& texture);

        struct SurfaceEditor
        {
            std::optional<Materials::Document> doc;
            AssetViewState prior;
            GraphCanvas::View view;
            Rect area;
            Materials::Key node = Materials::Surface;
            bool fit{}, closing{};
            std::string renderError, failedSlot;
            Thumbnail lastPreview;
        } surfaceEditor;
        static Id MaterialPortId(Materials::Port port)
        {
            return (Id(port.node) << 8) | (Id(port.socket) << 1) | Id(port.output);
        }
        static Materials::Port MaterialPort(Id value)
        {
            return {Materials::Key(value >> 8), Materials::Key((value >> 1) & 127), (value & 1) != 0};
        }
        void OpenMaterial();
        void MaterialChanged(bool focus = false);
        bool RenderMaterial();
        void SaveMaterial();
        void LeaveMaterial();
        bool CloseMaterial();
        void ShowMaterialMenu(Point point, bool masters);
        void MaterialAction(Action action, Id value);
        void MaterialCommit(Action action, Id value);
        void MaterialRelease(const Button& button, Point point);
        void DrawMaterial(Canvas& c);
        void DrawMaterialGraph(Canvas& c);
        void DrawMaterialInspector(Canvas& c, Rect panel);

        struct CreatedAssets
        {
            AssetsUI::Definitions library;
            std::string error;
            Id visual{}, record{}, parent{};
            AssetsUI::Kind kind{};
            bool confirm{}, reveal{};
        } created;
        struct DefinitionEditor
        {
            Id id{};
            std::deque<AssetsUI::Definition> undo, redo;
            GraphCanvas::View view;
            Rect area;
            Key node{}, current{};
            float speed{};
            int scroll{}, listScroll{};
            bool fit{};
            Id origin{}, pending{};
        } definition;
        std::optional<DefinitionEditor> parentTree;
        struct BrowserItem { Action action; Id id; };
        std::vector<BrowserItem> BrowserItems() const;
        void DrawCreatedCard(Canvas& c, Rect rect, BrowserItem item);
        void DrawCreatedInfo(Canvas& c, Rect rect, bool edit);
        void CreatedAction(Action action, Id value);
        void CreatedCommit(Action action, Id value);
        void CheckName(const std::string& path, Id visual = 0, Id record = 0, Id imported = 0) const;
        void PickCreated(bool visual, Id id, bool reveal = false);
        void OpenDefinition(Id id);
        void SaveDefinition(AssetsUI::Definition item);
        void RestoreDefinition(bool redo);
        void DefinitionAction(Action action, Id value);
        void DefinitionCommit(Action action, Id value);
        void DrawDefinition(Canvas& c);
        void DrawStates(Canvas& c, const AssetsUI::Definition& item);
        void AIAction(Action action, Id value);
        void AICommit(Action action, Id value);
        void AIChoices(Action action, Id value);
        void DrawStateTree(Canvas& c, const AssetsUI::Definition& item);
        void DrawStateInspector(Canvas& c, Rect area, const AssetsUI::Definition& item);
        void DrawQuery(Canvas& c, const AssetsUI::Definition& item);
        void DrawBlackboard(Canvas& c, Rect area, Id id);
        int DrawAgentDetails(Canvas& c, int x, int y, int w, Id actor);
        void StateRelease(const Button& button, Point point);
        void ApplyRecord();
        struct MenuItem
        {
            Action action;
            Id value;
            std::string title, description;
            Icon icon;
        };
        struct ContextMenu
        {
            Point origin{};
            Rect area{};
            std::string title, filter;
            std::optional<Port> originPin;
            std::vector<MenuItem> items;
            std::vector<std::size_t> visible;
            int scroll{}, selected{}, rows{};
            bool Open() const { return !title.empty(); }
        } menu;
        void ShowCreateMenu(Point point, bool bases = false, bool selection = false);
        void ShowGraphMenu(Point point, std::optional<Port> from = {});
        bool RightClick(Point point);
        void MenuInput(const App::Event& event, Point point);
        void UpdateMenu();
        void DrawMenu(Canvas& c);
        void InvokeMenu(std::size_t index);

        Board graph;
        bool graphOpen{}, fitGraph{};
        int paletteScroll{}, inspectorScroll{};
        std::string paletteFilter;
        std::vector<std::string> macros;
        void ScanMacros();
        void SaveMacro(const std::string& name);
        void AddPaletteItem(Action action, Id value, Point point, std::optional<Port> from = {});
        Point pan{};
        float zoom = 1;
        Id part{};
        void GraphAction(Action action, Id value = 0);
        void CommitGraph(const Button& field);
        void FrameGraph();
        void ZoomGraph(Point mouse, int direction);
        void GraphDown(Button control);
        void GraphRelease(Button control, Point end);
        void DebugGraph(bool step);
        void DrawGraph(Canvas& c);
        void DrawNodes(Canvas& c);
        void DrawPalette(Canvas& c);
        void DrawInspector(Canvas& c);
        void DrawTrace(Canvas& c);
        Point GraphPoint(int x, int y) const;
        Point NodePosition(Key key) const;
        Point PinPosition(Port port) const;
        static Id PortId(Port port) { return (Id(port.node) << 8) | Id(port.socket); }
        static Port ToPort(Id id) { return {Key(id >> 8), Socket(id & 255)}; }
        void ClipZones(std::size_t start, Rect area);

        Render::Viewport& View() { return views[layout.tab]; }

        bool Playing() const { return document->State() != Mode::Edit; }
        bool CanEditGraph() const { return !Playing() && !document->Map().classes.contains(graph.asset); }
        bool Editing(Action action, Id value = 0) const;
        std::vector<std::pair<Action, std::string>> FindCommands() const;
        void Begin(Button field, std::string initial);
        void Commit();
        void KeyInput(const App::Event& key, std::vector<App::Event>& navigation);
        void Click(Button button);
        Button Hit(Point point) const;
        void Release(Point point);
        void Select(Selection ids);
        void Refresh(bool assets = false);
        void Reimport(bool starting = false, AssetTools::Content* candidate = nullptr);
        void LoadLevel();
        struct PlaySession
        {
            std::array<Render::Camera, 2> original;
            unsigned tab{};
            Scene::Handle controlled{};
            bool freeCamera{};
            Render::Viewport camera{960, 540};
            // Destroy the swap chain before its window.
            std::unique_ptr<App::Window> window;
            std::unique_ptr<RHI::Device> device;
        };
        std::unique_ptr<PlaySession> play;
        void Play(Mode mode, bool newWindow = false);
        void StopPlay();
        void Possess();
        void FollowActor();
        void ControlActor(const Render::InputFrame& input);
        void PollPlayWindow(float seconds);
        void PlayWindowInput(Render::InputFrame frame);
        void Standalone();
        void SwitchProject(std::size_t index);
        void SaveThumbnail();
        void Report();
        void Snapshot(const fs::path& path) const;
        void AfterEdit();
        void Route(Render::InputFrame input);
        void Wheel(Point point, int amount, std::vector<App::Event>& navigation);
        void Arrange(int w, int h, float scale);
        void DrawTop(Canvas& c);
        void DrawView(Canvas& c);
        void DrawActors(Canvas& c, Rect panel);
        void DrawDetails(Canvas& c, Rect panel);
        void DrawShelf(Canvas& c);
        void DrawStatus(Canvas& c);
        void DrawCard(Canvas& c, Rect rect, Id prefab);
        void Zone(Rect rect, Action action, std::string hint, Id value = 0);
        void Tool(Canvas& c, Rect rect, Action action, Icon icon, std::string hint, Id value = 0, bool active = false,
                  bool enabled = true);
        void InputBox(Canvas& c, Rect rect, Action action, const std::string& value, Id field = 0, bool filter = false);
        std::vector<Render::Item> Preview(Id prefab) const;
    };
}
