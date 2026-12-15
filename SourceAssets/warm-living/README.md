# 暖居 Warm Living 1.0.0

從 Homeform 客廳的 AI 寫實化效果圖重新生成四種表面，原始圖集為 atlas.png。這是配色與材質的重建，無法當作實測物理參數。深灰編織、焦糖橘絨布、橡木與暖米色灰泥的預設重複寬度依序為 17、22、65、110 公分。

在 Windows 專案根目錄執行 `./Scripts/build_warm_living.ps1`。腳本使用 .NET Framework 4 的 C# 編譯器，取各區中心 600 像素，在各軸以 88 像素交疊混合，生成 512 × 512 的色彩貼圖，再以週期邊界差分估算法線與粗糙度。封裝檔為 `Saved/Materials/Homeform-warm-living-1.0.0.zip`。從目錄按「安裝物件或材質包…」選取 ZIP，在材質清單找「暖居」。

執行攝影測試時，除 `-HomeformDesignSmoke -HomeformPhotoSmoke` 及 `-HomeformMaterialTest=<材質 ZIP 所在目錄>` 外，加上 `-HomeformWarmLiving=<暖居 ZIP 絕對路徑>`。測試使用隔離的套件資料夾。範例專案另需 lounge 1.10.0 與 wood 1.0.0。
