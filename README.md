# Homeform B09F14 — Unreal / Lumen 原型

此為獨立的 Unreal Engine 5.9 居家設計遊戲 repository，由 Godot 版 Homeform 移植。開啟後是平面圖，操作方式沿用 Godot 版：平面圖／3D／人物視角三種視圖、滑鼠跟隨放置、分類目錄，以及以「物件套件」安裝家具。進度與已知限制請見 [MIGRATION.md](MIGRATION.md) 與 [DEVELOPMENT.md](DEVELOPMENT.md)。

## 啟動

需要 Unreal Engine 5.9、Visual Studio 2022 的 C++ 編譯工具與 Windows SDK 10.0.22621 或更新版本。

雙擊 `Play-B09.cmd`，或在此目錄執行：

```powershell
.\Start-B09.ps1
```

腳本先編譯，首次自動生成地圖，然後開啟可玩的視窗。引擎會依序在 `F:\Epic\UE_5.9`、`%USERPROFILE%\Epic Games\UE_5.9`、`%ProgramFiles%\Epic Games\UE_5.9` 尋找。其他位置可用 `-EngineRoot` 指定。`-EditorOnly` 開啟編輯器；`-BuildScene` 依 JSON 重新生成地圖（會取代生成地圖內的手動修改，請先備份）；`-Package` 打包至 `Saved\Packaged`。

也可以開啟 `HomeformB09.uproject`，在 `/Game/B09/Maps/B09F14` 按 Play。`SceneBuilder.uproject` 僅供不含 C++ 的編輯器場景生成，遊戲請開啟主專案。

## 操作

啟動後為平面圖。左上角三個分頁切換視圖。

| 視圖 | 說明 |
| --- | --- |
| 平面圖 | 正上方俯視（正交），40 m 地面與 1 m 格線 |
| 3D | 可旋轉的剖面視角（天花板隱藏） |
| 人物視角 | 以放在場景裡的人物眼睛高度行走 |

### 平面圖／3D

| 操作 | 功能 |
| --- | --- |
| 左鍵點選／拖曳 | 選取／在地面移動 |
| 中鍵拖曳、滾輪 | 平移、縮放（WASD 也可平移） |
| 右鍵拖曳 | 旋轉視角（僅 3D） |
| Home | 回到房間 |
| Tab、P | 平面圖↔3D、進入人物視角 |
| Q / E | 旋轉 15° |
| Delete、Ctrl+D | 刪除、複製 |
| Ctrl+Z / Ctrl+Y | 復原／重做 |
| Ctrl+S | 儲存到 `Saved\Projects`（不覆寫開啟的原檔） |
| K、U | 鎖定選取物件、凍結／解除結構 |
| F、M、N | 選取燈具開關、燈具總開關、日光／夜間 |
| G | 畫質：標準／高畫質（Lumen 全域光與反射），會記住 |

放置：在左側目錄點選物件後，半透明預覽跟著滑鼠，左鍵放下，右鍵／Esc 取消。目錄分為結構、家具（椅子、沙發、床、桌子、架子、收納櫃、地毯、其他配件，可收合）、廚房、燈光、人物，可用名稱搜尋。

### 物件套件

家具來自套件，格式與 Godot 版相同（`catalog.json`，`format: homeform-model-pack-v1`，模型為 GLB）。目錄下方：

- 「可安裝的套件」列出隨專案附帶的套件（`SourceAssets\model-packs`），按「安裝」。
- 「從檔案安裝套件…」可選套件 ZIP，或套件資料夾裡的 `catalog.json`。
- 安裝前會顯示名稱、版本、物件數量與安裝位置；確認後才寫入 `Saved\model-packs\<id>\<版本>`。
- 「已安裝的物件套件」可移除（需按兩次確認）。已放在場景裡的家具不會被刪除。

隨附套件的模型已預先轉成 Unreal 網格；其他套件的 GLB 在執行時直接載入（只取基本色貼圖，且沒有 Lumen 距離場，間接光較粗略）。

### 人物視角

目錄「人物」放一個人物（只能放在可站立的地板上），選取後按 P 或「人物視角」分頁；沒有人物時會先請你放一個。

| 操作 | 功能 |
| --- | --- |
| WASD／方向鍵 | 行走 |
| 左鍵點地板 | 自動繞過家具走到該處 |
| 右鍵拖曳 | 轉動視角 |
| X | 坐到最近的座椅／起身 |
| Esc | 回到平面圖，人物留在走到的位置 |

結構預設凍結。解除後修改的牆、地板會改用執行時方塊重建，原本的預建網格隱藏；復原後自動換回。啟動時若 `Saved\Projects\B9.homeform.json` 存在會優先載入，也可用 `-HomeformProject=<路徑>` 指定專案。

房間預設是空的，沒有內建燈具（原本客廳天花板的燈槽已移除）；光線來自放進去的燈具與日光（N）。修改 `SourceAssets\Projects\B9.homeform.json` 後，要執行 `.\Start-B09.ps1 -BuildScene` 與 `python Scripts\prepare_runtime.py` 重建地圖與執行時資料。

下照式吊燈的光打到地板、桌面後的反彈由 Lumen 計算，需在「高畫質」才有；「標準」只有直接照到的地方會亮。

## 照明做法

客餐廳設四段上照燈槽，遮光底板與側唇為實體幾何，Rect Light 朝上照天花板，使用 Lumen 軟體光線追蹤計算反彈，沒有用隱藏點光源填亮房間。Rect Light 的亮度採流明；數值僅供視覺原型，未做照度校正。

建築以獨立靜態網格方塊生成，使用專案內的距離場網格，適用 Lumen 軟體追蹤。無需 RTX，但需要支援 DX12/SM6 的顯卡。所有建築尺寸從公尺轉成公分，座標採 `Unreal(X,Y,Z)=Godot(X,Z,Y)*100`，旋轉方向同步轉換。

門保持開口；窗戶只有窗框，尚未加玻璃與開門動畫。天花板依室內地板區塊生成。燈槽為本原型新增設計，並非原始 CAD 的既定裝潢。牆地材質是原配色的 PBR 材質，沒有宣稱重現所有原材質紋理。尚未移植 Godot 的自訂材質 shader、家具擺放、存檔及模型套件。

## 驗證與重建

```powershell
& 'F:\Epic\UE_5.9\Engine\Binaries\ThirdParty\Python3\3.13\Win64\python.exe' Scripts\check_geometry.py
```

場景生成日誌在 `Saved\Logs`，成功標記為 `B09_SCENE_BUILD_OK`，幾何摘要在 `Saved\scene-manifest.json`。

本機已完成 Development Editor C++ 編譯與實際遊戲啟動，使用 Unreal 5.9、Visual Studio 14.44.35230、Windows SDK 10.0.26100、RX 480 8GB。建築檢查驗證 152 個區塊的 Unreal 實際位置與包圍盒、所有門窗開口，以及四個燈槽光源朝向。自動遊戲檢查另有地板碰撞斷言，並輸出燈槽暖光、GI 關閉、全關燈、日光、冷白光的截圖。

遊戲自動檢查可用以下指令重跑，約 90 秒後自動關閉：

```powershell
& 'F:\Epic\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' "$PWD\HomeformB09.uproject" /Game/B09/Maps/B09F14 -game -RenderOffscreen -B09Smoke -windowed -ResX=1280 -ResY=800 -unattended
```

日誌完成標記為 `B09_SMOKE_COMPLETE`，截圖在 `Saved\Screenshots`。把 `-B09Smoke` 換成 `-HomeformDesignSmoke` 可檢查佈置流程（放置、移動、鎖定、改牆與復原、複製刪除、存讀檔、坐下起身），完成標記為 `HOMEFORM_DESIGN_SMOKE_COMPLETE failures=0`。這些是功能與畫面檢查，並非照度校正或正式效能基準測試。
