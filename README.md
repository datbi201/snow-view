# SnowView

[Tiếng Việt](#tiếng-việt) · [English](#english) · [Ảnh minh họa / Screenshots](#ảnh-minh-họa--screenshots)

## Tiếng Việt

SnowView mở rộng trình xem và chỉnh ảnh của [Snow Shot](https://github.com/mg-chao/snow-shot) do [mg-chao](https://github.com/mg-chao) phát triển. Các thay đổi dưới đây bao quát từ [Snow Shot v1.6.5](https://github.com/mg-chao/snow-shot/releases/tag/v1.6.5_snow-shot) đến **SnowView 1.6.5-0.4**.

[Mã nguồn SnowView 1.6.5-0.3](https://github.com/datbi201/snow-view/tree/1.6.5-0.3) · [So sánh bản gốc với 1.6.5-0.3](https://github.com/datbi201/snow-view/compare/v1.6.5_snow-shot...1.6.5-0.3) · [Tài liệu Snow Shot gốc](#snow-shot)

### Từ 1.6.5-0.1 đến 1.6.5-0.3

- **Mở và duyệt ảnh trên Windows.** Lệnh `--view-with-snow-shot` mở tệp trực tiếp trong cửa sổ xem và chỉnh ảnh. Dải ảnh thu nhỏ (filmstrip) cho phép chuyển giữa các tệp cùng thư mục. Dòng thông tin hiển thị tên tệp, kích thước, dung lượng và vị trí ảnh trong danh sách.
- **Thanh công cụ ảnh riêng.** Có lật ngang, lật dọc, xoay, crop, chỉnh ảnh, Auto Enhance, bộ lọc, Fit và 1:1. Bản 0.3 tăng kích thước nút trên thanh công cụ ảnh. Cả thanh công cụ ảnh và thanh chú thích đều có thể kéo và bám vào bốn cạnh cửa sổ.
- **Crop & Straighten trong bảng bên phải.** Chọn tỷ lệ tự do, tỷ lệ gốc, 1:1, 4:3, 16:9 hoặc 3:2. Khi chỉnh góc theo bước 1°, ảnh xoay phía sau khung crop giữ thẳng. Khung có thể mở rộng ra ngoài mép ảnh với ba tùy chọn điền nền **Auto**, **White** và **Empty**.
- **Xác nhận trước khi gộp chú thích.** Khi ảnh có chú thích, Crop, Rotate và Flip hỏi trước khi gộp chúng vào ảnh. Undo có thể khôi phục các lớp chú thích có thể chỉnh sửa được trong phạm vi 10 lệnh tiếp theo.
- **Chỉnh ảnh với xem trước trực tiếp.** Có các điều khiển độ sáng, tương phản, bão hòa và độ nét, cùng Auto Enhance và 10 bộ lọc màu với thanh cường độ. Các thao tác chỉnh màu tác động lên ảnh nền để chú thích vẫn có thể chỉnh sửa.
- **Save As theo tệp đang mở.** Hộp thoại lưu bắt đầu tại thư mục của ảnh hiện tại và điền sẵn tên tệp.

### Mới trong SnowView 1.6.5-0.4

- **Chỉnh sửa bằng ứng dụng bên ngoài.** Trên Windows, bấm biểu tượng bút chì **Edit with** để mở ảnh đang xem trong **Paint**, **PhotoCraft** hoặc chọn ứng dụng khác qua **Choose another app…**. Nếu có sửa đổi chưa lưu, chọn **Save and open**, **Open original** hoặc **Cancel**. Khi quay lại SnowView, ảnh được tải lại nếu tệp thay đổi trên đĩa và cửa sổ không có chỉnh sửa chưa lưu. Nếu có, SnowView hỏi tải lại hay giữ chỉnh sửa hiện tại.
- **Save và Save As thay cho Quick save.** **Ctrl+S** ghi thẳng vào tệp hiện tại và chuyển sang Save As nếu ảnh chưa có đường dẫn. **Ctrl+Shift+S** luôn mở hộp thoại lưu để chọn tên tệp, thư mục và tùy chọn định dạng.
- **Sửa bố cục thanh công cụ ở tỷ lệ hiển thị 100%.** Các nút **Save** và **Crop Rows** giữ đúng kích thước sau khi đổi tỷ lệ hiển thị.

## English

SnowView extends the image viewer and editor in [Snow Shot](https://github.com/mg-chao/snow-shot) by [mg-chao](https://github.com/mg-chao). The changes below cover [Snow Shot v1.6.5](https://github.com/mg-chao/snow-shot/releases/tag/v1.6.5_snow-shot) through **SnowView 1.6.5-0.4**.

[SnowView 1.6.5-0.3 source](https://github.com/datbi201/snow-view/tree/1.6.5-0.3) · [Compare upstream with 1.6.5-0.3](https://github.com/datbi201/snow-view/compare/v1.6.5_snow-shot...1.6.5-0.3) · [Original Snow Shot documentation](#snow-shot)

### Changes through 1.6.5-0.3

- **Open and browse images on Windows.** The `--view-with-snow-shot` command opens files directly in the image viewer and editor. The filmstrip lets you switch between files in the same folder. The information bar shows the filename, dimensions, file size, and position in the list.
- **Dedicated image toolbar.** Flip horizontally or vertically, rotate, crop, adjust the image, use Auto Enhance or filters, fit the image to the window, or view it at 1:1. Version 0.3 enlarges the image toolbar buttons. The image and annotation toolbars can both be dragged and snapped to any of the four window edges.
- **Crop & Straighten in the right pane.** Choose Free, Original, 1:1, 4:3, 16:9, or 3:2. Adjusting the angle in 1° increments rotates the image behind a level crop frame. The frame can extend beyond the image, with **Auto**, **White**, and **Empty** fill options.
- **Confirm before flattening annotations.** When annotations are present, Crop, Rotate, and Flip ask before merging them into the image. Undo can restore editable annotation layers within the next 10 commands.
- **Image adjustments with live preview.** Adjust brightness, contrast, saturation, or sharpness, use Auto Enhance, or choose from 10 color filters with an intensity slider. Color edits apply to the base image and keep annotations editable.
- **Save As starts from the current file.** The dialog opens in the current image's folder and prefills its filename.

### New in SnowView 1.6.5-0.4

- **Edit in an external app.** On Windows, click the **Edit with** pencil icon to open the current image in **Paint** or **PhotoCraft**, or select a different editor through **Choose another app…**. For unsaved changes, choose **Save and open**, **Open original**, or **Cancel**. When you return to SnowView, it reloads a file changed on disk if there are no unsaved edits. Otherwise, it asks whether to reload or keep the current edits.
- **Save and Save As replace Quick save.** **Ctrl+S** writes to the current file and opens Save As for images without a file path. **Ctrl+Shift+S** always opens the save dialog so you can choose the filename, folder, and format options.
- **Toolbar layout fix at 100% display scaling.** The **Save** and **Crop Rows** buttons retain their intended size after a change in display scaling.

## Ảnh minh họa / Screenshots

### Xác nhận gộp chú thích / Flatten annotations

![Hộp thoại Flatten annotations với nút Cancel và Flatten and continue, phía dưới là filmstrip và thông tin ảnh](docs/imgs/snowview/flatten-annotations.png)

### Crop & Straighten

![Khung crop giữ thẳng trên ảnh đang xoay 14 độ, cạnh bảng tỷ lệ và lựa chọn nền mở rộng](docs/imgs/snowview/crop-and-straighten.png)

### Bộ lọc màu / Color filters

![Bảng Color filters với 10 bộ lọc, Sepia đang được xem trước và thanh Intensity ở 100 phần trăm](docs/imgs/snowview/color-filters.png)

### Chỉnh sửa bằng ứng dụng bên ngoài / Edit in an external app

![Menu Edit with trên thanh công cụ SnowView hiển thị Paint, PhotoCraft và Choose another app](docs/imgs/snowview/edit-with-external-app.png)

---

<div align="center">
  <a href="https://snowshot.top">
    <img src="docs/imgs/app-icon.png" width="112" height="112" alt="Snow Shot logo">
  </a>

  <h1>Snow Shot</h1>

  <p><strong>Capture. Annotate. Keep creating.</strong></p>
  <p>A free, open-source screenshot and screen recording tool for Windows and macOS.</p>

  <p>
    <a href="https://github.com/mg-chao/snow-shot/releases"><img src="https://img.shields.io/github/v/release/mg-chao/snow-shot?style=flat-square&amp;color=9254DE&amp;logo=github&amp;label=release" alt="Latest release"></a>
    <a href="https://github.com/mg-chao/snow-shot/releases"><img src="https://img.shields.io/github/downloads/mg-chao/snow-shot/total?style=flat-square&amp;color=1677FF&amp;label=downloads" alt="Total GitHub release downloads"></a>
    <a href="https://github.com/mg-chao/snow-shot/stargazers"><img src="https://img.shields.io/github/stars/mg-chao/snow-shot?style=flat-square&amp;color=B88718&amp;label=stars" alt="GitHub stars"></a>
    <a href="https://github.com/mg-chao/snow-shot/commits"><img src="https://img.shields.io/github/last-commit/mg-chao/snow-shot?style=flat-square&amp;color=389E8D&amp;label=last%20commit" alt="Latest commit"></a>
    <a href="snow_shot/COPYRIGHT"><img src="https://img.shields.io/badge/license-GPL--3.0--or--later-81B950?style=flat-square" alt="GPL-3.0-or-later license"></a>
  </p>

  <p>
    <a href="#download"><img src="https://img.shields.io/badge/Windows-x64%20%7C%20ARM64-0078D4?style=flat-square" alt="Windows x64 and ARM64"></a>
    <a href="#download"><img src="https://img.shields.io/badge/macOS-15%2B-64748B?style=flat-square&amp;logo=apple&amp;logoColor=white" alt="macOS 15 and later"></a>
    <a href="docs/development.md"><img src="https://img.shields.io/badge/C%2B%2B-00599C?style=flat-square&amp;logo=cplusplus&amp;logoColor=white" alt="Built with C++"></a>
    <a href="docs/development.md"><img src="https://img.shields.io/badge/Qt-2E8B57?style=flat-square&amp;logo=qt&amp;logoColor=white" alt="Built with Qt"></a>
    <a href="docs/development.md"><img src="https://img.shields.io/badge/Rust-A65332?style=flat-square&amp;logo=rust&amp;logoColor=white" alt="Built with Rust"></a>
  </p>

  <p>
    <a href="https://snowshot.top"><strong>Website</strong></a> ·
    <a href="https://github.com/mg-chao/snow-shot/releases"><strong>Download</strong></a> ·
    <a href="https://github.com/mg-chao/snow-shot/issues">Report a bug</a> ·
    English · <a href="README.zh-CN.md">简体中文</a>
  </p>
</div>

<br>

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/readme/showcase-dark.svg">
    <img src="docs/images/readme/showcase.svg" width="100%" alt="An illustration of Snow Shot's tools: select a region, annotate an image, pin a reference, extract text, and record the screen.">
  </picture>
</p>

<p align="center"><sub>A little capture. A clearer idea. An illustrated look at the Snow Shot toolkit.</sub></p>

## ✨ Features

- 📸 **Capture what matters.** Select a region, capture the focused window or current monitor, set a delay, or take a scrolling screenshot.
- ✏️ **Make your point.** Add arrows, shapes, text, numbered steps, highlights, blur, and more. Edit existing images with the same drawing tools.
- 📌 **Keep references close.** Pin images and clipboard content above other windows, then organize and restore your pins.
- 🔎 **Turn pixels into text.** Extract text with local OCR and read QR codes. Optional online services add translation, table recognition, and AI conversion.
- 🎬 **Show how it works.** Record your screen, include system or microphone audio, and export video or GIF, APNG, and WebP animations.
- 🧩 **Finish the picture.** Stitch images, split them into pieces, or sketch on a full-screen canvas.
- 🎨 **Make it yours.** Customize shortcuts, toolbars, themes, and export preferences. Use the interface in English, Simplified Chinese, Traditional Chinese, or Russian.
- 🔌 **Connect your workflow.** Enable MCP integration to let a compatible AI client use supported Snow Shot tools.

Core capture, annotation, recording, standard OCR, and QR recognition run on your device.
Translation, advanced recognition, AI conversion, and cloud uploads use the services you choose.
MCP is optional and off by default. See the [privacy policy](docs/snow-shot-privacy-policy.en.md).

<a id="download"></a>

## 📦 Download

[![WinGet](https://img.shields.io/badge/WinGet-0078D4?style=flat-square)](docs/snow-shot-releases.md#winget)
[![Scoop](https://img.shields.io/badge/Scoop-2E8B57?style=flat-square)](docs/snow-shot-releases.md#scoop)
[![Homebrew](https://img.shields.io/badge/Homebrew-B88718?style=flat-square&logo=homebrew&logoColor=white)](docs-macos-build.md#homebrew-installation)

Get Snow Shot from [GitHub Releases](https://github.com/mg-chao/snow-shot/releases).
Choose a package for your operating system and processor.

| Platform | Packages |
| --- | --- |
| **Windows · x64 / ARM64** | Installer or portable ZIP; the full edition's offline installer includes the default OCR resources. |
| **macOS 15+ · Apple Silicon / Intel** | DMG or Homebrew; availability depends on the architectures included in the release. |

<details>
<summary><strong>Windows · WinGet</strong></summary>

```powershell
winget install --exact --id mg-chao.snow-shot --source winget
```

The package includes the default OCR resources and can include published beta versions.
See [WinGet installation and updates](docs/snow-shot-releases.md#winget).

</details>

<details>
<summary><strong>Windows · Scoop</strong></summary>

Install the Windows x64 portable edition from the official Extras bucket:

```powershell
scoop bucket add extras
scoop install extras/snowshot
```

Quit Snow Shot before upgrading with `scoop update snowshot`; use Scoop to manage
updates. Settings and history persist across upgrades and ordinary uninstall.
See [Scoop installation and updates](docs/snow-shot-releases.md#scoop).

</details>

<details>
<summary><strong>macOS · Homebrew</strong></summary>

```sh
brew update
brew install --cask mg-chao/tap/snow-shot
```

To update, quit Snow Shot and run `brew upgrade --cask snow-shot`.
Project-signed releases preserve the same identity across DMG, script, and Homebrew
installation. First installation or migration may require macOS privacy permissions. See [installation and migration](docs-macos-build.md#homebrew-installation).

</details>

<details>
<summary><strong>Snow Shot or Snow Shot Mini?</strong></summary>

**Snow Shot** includes the full toolkit. **Snow Shot Mini** keeps capture, annotation,
pinning, recording, and manual text recognition, with OCR models downloaded on demand.
Mini omits QR, table, Markdown, HTML, LaTeX, translation, Extended Features, and API Configuration.

Mini is available for Windows and Apple Silicon Macs. Its text-recognition toolbar
button is hidden by default, and automatic recognition of pinned content is off.
See [edition details](docs/snow-shot-releases.md#snow-shot-mini-paired-releases).

</details>

## 🚀 Get started

1. **Set your shortcut.** Open Snow Shot and choose a capture action in **Global shortcuts**.
2. **Select and refine.** Capture a region, add annotations, or run text recognition.
3. **Keep it moving.** Copy the result, save it, or pin it beside your work. Use screen recording when a still image is not enough.

On macOS, follow the permission prompts for the features you use.
For installation help and platform notes, visit the [website](https://snowshot.top)
or the [macOS guide](docs-macos-build.md).

## 🛠 Development

Snow Shot is built with **C++ / Qt and Rust**.

```sh
git clone --recurse-submodules https://github.com/mg-chao/snow-shot.git
cd snow-shot
```

The [development guide](docs/development.md) covers platform setup, build commands,
focused validation, and the OCR submodule. See also the [macOS](docs-macos-build.md)
and [Windows ARM64](docs-windows-arm64-build.md) guides.

## 🤝 Contributing

Found a bug? [Open an issue](https://github.com/mg-chao/snow-shot/issues) with your
OS, Snow Shot version, and steps to reproduce it.

Only bug-fix PRs are reviewed. For new features or enhancements, start a community
discussion before submitting a PR. Read [CONTRIBUTING.md](CONTRIBUTING.md) and
[AGENTS.md](AGENTS.md) before making changes.

[![LINUX DO community](https://img.shields.io/badge/LINUX%20DO-Community-1677FF?style=flat-square)](https://linux.do)

## 📄 License

Snow Shot is licensed under [GPL-3.0-or-later](snow_shot/COPYRIGHT).
Components and bundled dependencies retain their respective licenses; see the
[repository license scope](LICENSE.md) and
[third-party notices](snow_shot/THIRD_PARTY_NOTICES.md).
