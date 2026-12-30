# 文字或參考圖設計與渲染審查

## 使用方式

開發版的「規劃房間」支援修改目前的設計稿。在離線模式設定既有的 OpenAI API key，或以 `-HomeformAiLocal` 開啟開發版。這裡的離線模式指不登入 Homeform，AI 直連仍需要網路。正式版透過伺服器規劃新房間，目前未提供本流程。

1. 用平面或 3D 模式打開設計稿，按 I，在「規劃房間」輸入需求，可選擇附上參考照。例如「使用現有家具與材質設計北歐風客餐廳，客廳要有電視和沙發，餐廳要有四人餐桌和吊燈，保留廚房動線。」若也要佈置廚房，請明確要求或加選廚房。
2. 按「送出」或 Ctrl+Enter，系統自動規劃、試擺、渲染和修正。可按「停止設計」，已送出的請求仍可能計費。
3. 點選對話裡的預覽圖片放大，核對保留的版本與未解決項目。「另存提案」可把試擺結果寫成另一份本機檔案。「套用到目前的設計稿」會修改文件，可一次復原。等待時若文件或素材清單有變動，請重新規劃。

## Design Agent

本機先處理家具索引、分區、規則與幾何檢查。最多六次直連請求，最多兩次額外查詢、三版試擺。每次請求預留 12,000 個輸出 token，送出前按累計用量與下一次輸入估計檢查 125,000 token 及 US$0.10 門檻。作為本機估算，實際帳單依模型費率和實際用量而定。耗盡預算或中途出錯時保留已試擺且可套用的最佳版本，未檢查完成時會提示。

- `inspect_assets` 可指定最多 12 個 I、M、T 編號，查詢區域、縮圖、材質色圖與 GLB primitive 的局部邊界。模型不能指定檔案路徑。邊界未套用節點變換，不能當作精準碰撞網格。
- `stage_design` 提交相對原稿的完整操作，包含新增、移動、旋轉、材質、照明。程式在副本逐項驗證，再按實際結果核對需求、門前淨空、餐桌與座位及燈具。缺件或跳過操作的版本優先級較低。
- `finish_design` 比較目前與先前的版本，可要求還原。模型對當前渲染的需求、配置、動線、風格、材質、燈光及細節分別評分，權重依序為 25、20、15、15、10、10、5。視覺評分是模型判斷，文字和房間辨識依賴關鍵字及地板標示，仍須核對。
- `Content/Homeform/Data/DesignCases/B09-NordicDaylight` 只作為測試資料，包含原始及完成配置與七張實景。設計請求不會讀取案例的座標、經驗或照片。

直連請求可能包含設計摘要、素材清單、家具與材質拼圖、範例圖、提案、使用者附件、檢查報告和每版最多七張室內截圖。截圖可能包含私人擺設。保留版本的預覽以 JPEG 隨對話存在本機，刪除對話時一併清除。測試模式另存於 Saved/Tests。

## 本機家具視覺庫

開發版按 I，切到「規劃房間」，按「建立／更新本機家具視覺庫」。這個按鈕只執行本機工作，不會送出設計要求。完成後會列出索引總數、更新、沿用、移除與略過數量。若略過了家具，先確認家具包的 GLB 和縮圖是否可讀。開啟其他設計稿不會切換索引。

系統從目前可放置的模型反查 `Saved/CatalogThumbs/v1`，未快取的模型使用現有家具目錄的縮圖產生器補圖。每次直連設計或審查前都會比對模型 ID、版本、名稱、類別、尺寸與縮圖內容。包含 AiLab 安裝完成的模型。SQLite 檔案位於 `Saved/RoomTools/visual-library.sqlite`，不儲存使用者的房間照片。當次目錄編號會依照最新清單重新配對。

本機使用 [CLIP ViT-B/32 的量化 ONNX 模型](https://huggingface.co/Xenova/clip-vit-base-patch32/tree/6b7c523703ae26e39be4b03774966f8571c7f523) 比對整張參考照和重疊局部區域。材質、造型和風格是模型推測，局部裁切並非精確的物件分割。尺寸初篩僅確認物件可放入至少一個區域，仍需核對指定房間的動線。排序會綜合特徵向量、分類、色彩與風格。一般最多取 10 類，每類 3 件。多區需求可增加類別。搜尋沿用文字或原始參考照，避免將試擺圖當作目標。

沒有附圖時，將文字中可辨識的風格與材質關鍵字轉成英文 CLIP 查詢，依房間類別優先選取候選家具。客餐廳同時保留茶几及餐桌高度的候選。材質依名稱、類別、色調及關鍵字排序，最多推薦 16 筆，並提供原有材質目錄。

直連時，候選拼圖和標籤會隨既有請求傳至 OpenAI，可能增加輸入費用。未取得拼圖會提示並退回文字目錄。若回覆列出具備寬、高的缺件，按「建立家具草稿」會將名稱、尺寸及說明帶入 AiLab。請核對尺寸並自行加入照片，按下建立前不會產生建模費用。

## Windows 開發環境

在專案根目錄使用 Python 3.11 和 uv。首次安裝需要網路。安裝腳本會下載固定版本的模型及切詞器並核對 SHA-256，不會建立索引。模型位於 `Saved/RoomTools/clip-b32`，新電腦需重新安裝。

```powershell
.\Scripts\RoomTools\setup.ps1
Saved/RoomTools/Scripts/python.exe Scripts/RoomTools/test_room_tools.py
Saved/RoomTools/Scripts/python.exe Scripts/RoomTools/test_visual_library.py
.\Play-B09.cmd
```

- OpenCV 從照片和預覽提取色盤、亮度、對比、邊緣密度供 AI 比較。光照會影響數值。
- Geometry Script 計算家具旋轉後的外接矩形。OR-Tools CP-SAT 在同一地板區域內，對新加入的落地沙發、床、椅、桌和櫃求最小總位移，先限制每軸 40 cm，確定無解後再試一次 80 cm。避開現有地面障礙、門前 80 cm 及其他參與求解的家具。旋轉外接框會保守估算。這一步不處理群組、移除、舊物件移動或全屋路徑連通性。請核對支撐面上的擺飾。無解或工具失敗時保留原提案並提示。
- 試套用使用文件深拷貝，PCG 點位的空間界限用來過濾可能卡在高物件裡的機位。優先選擇變更集中的區域，再補其他有變更的區域，用 SceneCapture2D 從不同方向取景，再還原文件與燈光。編輯器第一次渲染會等待用到的材質與貼圖編譯，可能需要數十秒。優先涵蓋變更區域，再補反向視角，仍可能有遮擋。
- Python 工作在程式背景啟動。暫存檔位於 Saved/RoomTools，正常完成會清除。若環境未安裝，保留 AI 原本的圖片能力並顯示警告。

## 不連線的整合測試

先建置 HomeformB09Editor。測試需要可渲染的 GPU 和已安裝的家具與材質包，以 B09 的十件家具驗證壁掛電視、吊燈、窗簾、地毯和靠墊，再使用兩張重疊的椅子驗證座標調整、兩個機位、影像量測及還原。

```powershell
& "$env:USERPROFILE/Epic Games/UE_5.9/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "$PWD/HomeformB09.uproject" -game -RenderOffscreen -ResX=1600 -ResY=900 -HomeformDesignSmoke -HomeformFurnishSmoke -HomeformReviewSmoke -HomeformNordicSmoke -HomeformAgentSmoke "-HomeformPackRoot=$PWD/Saved/model-packs" -unattended -stdout
```

測試用模擬模型先查詢零件，再故意漏放電視，收到試擺報告後補回，核對最佳版、停止、預算與過期回覆。檢查日誌中的 `HOMEFORM_AGENT`、`Saved/Tests/nordic-0.jpg`、`Saved/Tests/nordic-1.jpg`，以及日誌的 `HOMEFORM_NORDIC count=10 views=2`、`HOMEFORM_REVIEW` 與 `HOMEFORM_FURNISH_COMPLETE failures=0`。測試沒有使用雲端模型，不代表每張照片的風格都能準確還原。
