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
