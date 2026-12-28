# 獨立 Unreal repository 開發紀錄

主 repository：`E:\HomeformUnreal`，初始提交 `48a4951`。

移植分支：`codex/unreal-migration`。目前工作樹：`C:\Users\Strollist\.codex\worktrees\homeform-unreal\HomeformUnreal`。

這是獨立本機 repository，來源模型與材質已包含在 `SourceAssets`；執行或重建不依賴 Godot 專案目錄。原始模型的 catalog、授權與來源資訊一起保留。

## 已驗證的基礎

- `Scripts/check_models.py`：174 個 GLB、386675 個三角形，節點變換、尺寸及底部高度檢查通過。
- `Scripts/import_catalog.py`：174 個模型均已生成 Unreal 靜態網格及原 PBR 材質；metadata 包含座位、燈具、尺寸、原檔 SHA1，輸出至 `Content/Homeform/Data/catalog.json`。
- `HomeformDocument`：保留未知 JSON 欄位與缺少的資產參考；讀檔驗證、結構／個別鎖定、變更快照、Undo/Redo、存檔備份與替換。
- Unreal Automation `Homeform.Document.CompatibilityAndLocks` 已通過。
- `AHomeDesignItem`：執行時建立可移動的原模型、碰撞、燈具及座位位置。沒有依賴 Editor-only API。
- `-HomeformModelSmoke`：在既有 B09 地圖中產生沙發、椅子、桌子及落地燈，測試移動碰撞與坐下／起身視角。這是自動驗證入口，尚非正式佈置介面。

## 現行指令

```powershell
# 純 Python 來源模型檢查
& 'F:\Epic\UE_5.9\Engine\Binaries\ThirdParty\Python3\3.13\Win64\python.exe' Scripts\check_models.py

# 建立可打包模型（已準備的模型會略過）
& 'F:\Epic\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' "$PWD\SceneBuilder.uproject" /Engine/Maps/Entry "-ExecutePythonScript=$PWD\Scripts\import_catalog.py" -unattended -nosplash

# 資料層測試
& 'F:\Epic\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' "$PWD\HomeformB09.uproject" /Engine/Maps/Entry '-ExecCmds=Automation RunTests Homeform.Document' '-TestExit=Automation Test Queue Empty' -NullRHI -unattended -nosplash

# 執行時模型測試
& 'F:\Epic\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' "$PWD\HomeformB09.uproject" /Game/B09/Maps/B09F14 -game -RenderOffscreen -HomeformModelSmoke -ResX=1280 -ResY=800 -windowed -unattended
```

## 接續工作

1. 完成獨立 Windows 打包模型測試，確認 catalog JSON、軟參考模型、碰撞、燈光與坐下視角在 cooked build 可用。
2. 加入遊戲世界管理層：由 `HomeformDocument` 與 `architecture.json` 建立／更新 Actor；切換專案與復原後正確重綁資料。`architecture.json` 的 `source_id` 對應原物件 Id；既有 152 個部件已有實際尺寸的距離場網格。
3. 加入正式配置／漫遊模式與操作介面：搜尋目錄、放置、拖曳、旋轉、數字尺寸、鎖定、複製、刪除、存讀檔、復原。所有幾何修改必須經 Document，不能繞過凍結檢查。
4. 加入使用者觸發的座位與起身流程；起身需用膠囊碰撞找到安全位置。人物外觀暫不處理。
5. 串接材質與燈具控制，處理原套件與存檔資產解析，再做完整打包驗收。

## 已知仍需處理

- 目前一般啟動仍是最初燈光原型，尚未切換成正式居家編輯遊戲。
- 尚未實作任意 GLB 的遊戲內即時匯入；目前採原有模型的預先處理目錄，以確保可打包碰撞及 Lumen 資料。
- 任意新增／非等比例縮放結構的軟體 Lumen 品質需獨立驗證；既有 B09 精確網格優先保留。
- Cube 佔位物已加入明確 cooked reference；正式缺少模型情境仍待打包測試。
- 已加入模型來源 hash／管線版本標記及更新資產子目錄；原位更新 GLB 的失效重匯入流程仍需測試。
- 材質來源已複製，但原有牆地材質選擇、尺寸與旋轉控制尚未移植。
- 已精簡預設引擎外掛；輸入採明確的 Engine.PlayerInput／Engine.InputComponent，不依賴 Enhanced Input。

目標仍在進行中。不能以資產匯入或原型畫面，當作整套遊戲已完成。

## 暫停提交檢查點

使用者已暫停目標並要求提交目前變化。

- Windows 打包已成功，輸出在工作樹 `Saved/PackagedFinal/Windows`（不納入 Git）。
- 獨立模型測試標記 `HOMEFORM_MODEL_SMOKE_COMPLETE` 已出現；載入 174 個目錄項、四個樣本 Actor，動態碰撞與座位資料斷言通過。
- 輸入設定尾端重複的 Enhanced Input 設定已移除。
- RX 480 的未使用全域 shader PSO 預快取變體會失敗；以 `r.PSOPrecache.GlobalShaders=0` 關閉該預快取後，實際渲染及模型測試沒有再出現錯誤。必要管線仍按需建立。
- 修正設定已重新封裝，但在使用者暫停前，尚未對 `PackagedFinal` 跑不帶 `-ini` 覆寫的回歸測試。恢復工作後從此處開始。

## 2026-12-14 接續紀錄

工作目錄改為 `C:\Harvey\Pigeon\HomeDesignUnreal`，引擎在 `%USERPROFILE%\Epic Games\UE_5.9`。上方指令中的 `F:\Epic\UE_5.9` 請換成實際路徑。

新增檔案：

- `HomeformWorld`：文件與場景的同步。`BoxesOf` 與 `Scripts/build_scene.py` 的 `architecture()` 必須保持一致，否則未修改的結構會對不上預建網格而全部改成執行時方塊（`-HomeformDesignSmoke` 的第一、二項會失敗）。
- `HomeformPanel`：Slate 介面（目錄、屬性、狀態列）。按鈕設為不可取得焦點，避免點擊後快捷鍵失效。
- `B09GameMode` 的 `AB09Walker` 增加佈置模式、編輯指令與坐下／起身。

注意事項：

- 現有地圖裡的建築 Actor 沒有 `HomeformArchitecture` 標籤（地圖早於該標籤產生），因此綁定只靠網格名稱與位置。
- 預建天花板在佈置模式以 `bAffectIndirectLightingWhileHidden` 隱藏，仍參與 Lumen 反彈；另有一盞不投影的工作光只在佈置模式開啟。
- 接續清單第 2–4 項已有第一版；第 1 項（打包驗證）與第 5 項（材質、存檔資產解析、完整驗收）仍待處理。

## 2026-12-14 第二次接續紀錄

檔案分工：

- `HomeformPacks`：套件商店（自帶 ZIP 讀取）與 GLB 執行時載入。
- `HomeformDesign.cpp`／`HomeformWalk.cpp`／`HomeformDesignSmoke.cpp`：`AB09Walker` 的視圖與編輯、人物行走與尋路、自動檢查。`B09GameMode.cpp` 只留按鍵綁定、燈光與 HUD。
- `Scripts/build_runtime_materials.py`：產生 `M_PackModel`、`M_PackGlass`（執行時讀 GLB 用的不透明與透明材質；加 `-packonly` 只重建這兩個）、`M_Flat`、`M_Preview`。以 `SceneBuilder.uproject` 執行，**不可加 `-nullrhi`**（材質需要編譯）。

啟動參數：`-HomeformPackRoot=<資料夾>` 改套件安裝位置；`-HomeformRuntimeModels` 一律從套件 GLB 載入（不用預轉網格）；`-HomeformPackZip=<檔案>` 讓設計檢查另外測一次 ZIP 安裝。設計檢查使用 `Saved\Tests\model-packs`，不動使用者的套件。

注意事項：

- 設計鏡頭的曝光固定（夜 -2、日 -7 EV），工作地面是不受光材質，亮度以 `WorkspaceGlow()` 抵銷曝光；改曝光時要一起改。
- 平面圖／3D 會把 `r.AllowOcclusionQueries` 設為 0（否則俯視時地面偶爾被剔除成黑色），離開時還原。
- 格線用一般網格元件；改用 Instanced 元件時 `M_Flat` 的動態材質畫不出來。
- 編譯後立刻啟動編輯器曾出現一次引擎啟動階段的 `Code not found for generated code (package /Script/AIModule)`，重跑即正常。

## 2026-12-14 第三次接續紀錄：補齊 Godot 版的功能差異

範圍與逐項狀態見 `FEATURE-INVENTORY.md`，操作說明見 `README.md`。這裡只記維護時需要知道的事。

檔案分工（都在 `Source/HomeformB09`，`AB09Walker` 的成員函式依主題分檔）：

- `HomeformProject.cpp`：新增／開啟／儲存／另存、未儲存提醒、房間外殼的開口、平面圖備註。
- `HomeformEdit.cpp`：右側欄位的讀寫。欄位是路徑字串（`Width`、`Surface.Width`、`Properties.seat_tilt_degrees`、`Room.Openings.0.Center`），單位換算、範圍限制與幾個虛擬欄位（`Cord`、`ShadeDiameter`、`Mount`、`SeatHeight`、`SeatWidth`、`Clear0..3`）都在這裡。
- `HomeformInspector.cpp`：右側面板的內容。面板在「選取了什麼、有哪些區塊」改變時才重建，欄位值本身用 lambda 即時讀取。
- `HomeformAssist.cpp`：物件清單分組、燈源清單、光源位置標示、拖曳箭頭、凍結時的點擊穿透。
- `HomeformSeating.cpp`：座位幾何、坐下／站起來、坐著的人跟著座位移動。
- `HomeformAi.cpp`：AI 設計助理。向 HomeDesignApi 發出請求、檢查回傳的房間描述，並用內建物件建成新設計稿（`AHomeformWorld::NewRoom`）。金鑰、權限與額度都在伺服器。
- `HomeformMaker.*`：建立家具。每件家具一個資料夾（`job.json`、照片、`run-N`），在背景啟動 `Scripts/AiLab/make.mjs`，讀 `run-N/state.json` 的進度，取消時結束那個程序。成品是 `my-…` 套件，改版就是同一套件的新版本。畫面在 `HomeformMakerPanel.cpp`。打包版的工具在 `Content\Homeform\Maker`，由 `Scripts/package.ps1` 放入（含 Node.js）。
- `HomeformUpdates.*`：版本清單篩選、網址與校驗檢查、SHA-256、更新器腳本（不依賴遊戲類別，可單元測試）。`HomeformUpdateFlow.cpp`：更新視窗的 HTTP 流程與打包版自我檢查。

資料與資產：

- 專案檔（`FHomeformDocument`）是唯一的資料來源；`AHomeformWorld::Sync` 把它對到 Actor。非 B9 的專案全部走執行時方塊。
- `BoxesOf` 仍須與 `Scripts/build_scene.py` 的 `architecture()` 一致。窗的固定玻璃橫桿與拉門門片在 `ExtrasOf`，**不**預建在地圖裡：結構沿用預建區塊時，另外為這些部件建一個 Actor（`UsesBaked`）。
- `architecture.json` 每個區塊多了 `color`；物件顏色或材質與預建不同時改用執行時方塊。
- 材質：`Scripts/import_materials.py` 把 `SourceAssets/material-packs` 的 ZIP 匯入成貼圖並寫 `Content/Homeform/Data/materials.json`；`M_Surface` 依物件本身的尺寸計算貼圖座標（不是世界座標），所以移動物件時紋理跟著走。程式執行時不能安裝材質包。
- 人物：`Scripts/import_person.py` 匯入 `SourceAssets/Characters` 的站姿與坐姿（沿用模型套件的轉檔流程，頭髮、眉毛、睫毛改為鏤空材質）。
- 吊燈：加長吊線時模型維持等比例，另外補一段圓柱吊線與吸頂盤；縮短到比模型原本還短時仍是整體壓扁。

打包版：

- `Config/DefaultGame.ini` 設 `bUseIoStore=False`：內容以一般 pak 的散裝封包發佈，之後發佈的套件才能用同樣方式掛載（`prepared.pak`）。
- 使用者的檔案放在 `FHomeformUpdates::UserRoot()`：打包後是程式所在資料夾，開發時是 `Saved`。
- `Scripts/package.ps1` 不把任何套件帶進程式：每個套件各自發佈，由使用者從更新清單下載。開發時編輯器仍會把 `SourceAssets/model-packs` 列為可安裝的套件。
- 啟動參數：`-HomeformPackagedSmoke`（打包版自我檢查，可加 `-HomeformPackZip=` 測套件 ZIP、`-HomeformUpdateZip=` 直接把一個 ZIP 交給更新器）、`-HomeformUpdateFeed=<json>`（用存好的版本清單開更新視窗，不連網）、`-HomeformUpdateReady=`／`-HomeformProject=`（更新器重新啟動時使用）。`-HomeformUpdateZip=` 與 `-HomeformUpdateFeed=` 在 Shipping 版不存在；發佈版自 v0.1.16 起是 Shipping，要用這兩個參數請以 `Scripts\package.ps1 -Configuration Development` 打包。

注意事項：

- 更新器腳本內嵌在 `HomeformUpdates.cpp` 的字串裡。Mac 那段在 `#if PLATFORM_MAC` 內，Windows 編譯器仍會掃過它：裡面不能出現 `/*`。
- 更新器是從程式的 `Binaries\Win64` 啟動的：腳本開頭必須把 PowerShell 的位置**和**行程的工作目錄（`[Environment]::CurrentDirectory`）都移走，否則 `Binaries` 換不掉。
- 測更新器要用完整打包的結果；只把重新編譯的 `Binaries\Win64\HomeformB09.exe` 複製進打包資料夾會缺相依檔而無法啟動。
- `FString::StartsWith` 對空字串回傳 false；`catalog.json` 在 ZIP 最上層的套件曾因此被拒絕。
- `Scripts/import_catalog.py` 現在不會重存已經轉好的模型，也不再覆寫 `Content/Homeform/Data/B9.homeform.json`（該檔由 `prepare_runtime.py` 產生）。

已在打包版實測（2026-12-14）：自我檢查 0 項失敗；一個不在主程式裡的測試套件 ZIP 安裝後，`prepared.pak` 掛載成功、模型可載入；更新器在副本上完成換檔並重啟，使用者的 `Projects`、`model-packs` 保留，舊版留在 `.homeform-backup-…`；換檔失敗時還原成舊版並重新啟動（這是被上面第一點的錯誤意外測到的）。沒測過的：從 GitHub 實際下載、GitHub Actions 流程、所有 macOS 程式。
