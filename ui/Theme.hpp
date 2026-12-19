#pragma once

namespace a2d::ui {

// Tokens adapted from 21st.dev "Darkmatter" theme (serafimcloud):
// https://21st.dev/community/themes/darkmatter
inline constexpr const char* kDarkStylesheet = R"(
QWidget {
    background-color: #121113;
    color: #d4d4d4;
    font-family: "Adwaita Sans", "Fira Sans", "DejaVu Sans", sans-serif;
    font-size: 13px;
    selection-background-color: #e78a53;
    selection-color: #121113;
}

QMainWindow {
    background-color: #121113;
}

/* Top Studio Header */
#TopBar {
    background-color: #121212;
    border-bottom: 1px solid #222222;
}

#TopBrand {
    color: #eceae6;
    font-size: 14px;
    font-weight: 700;
    letter-spacing: -0.1px;
    background: transparent;
}

#TopBreadcrumbSep {
    color: #444444;
    font-size: 13px;
    background: transparent;
}

#ActiveDevicePill {
    color: #c1c1c1;
    font-size: 13px;
    font-weight: 500;
    background: transparent;
    padding: 0px 2px;
}

/* Left Navigation Rail */
#Sidebar {
    background-color: #121212;
    border-right: 1px solid #222222;
}

QListWidget#NavList {
    background-color: transparent;
    border: none;
    outline: none;
    padding: 10px 8px;
}

QListWidget#NavList::item {
    color: #888888;
    padding: 8px 10px;
    border-radius: 8px;
    margin: 1px 0px;
    font-weight: 500;
    font-size: 13px;
}

QListWidget#NavList::item:hover {
    background-color: #1b1a1c;
    color: #e8e6e3;
}

QListWidget#NavList::item:selected {
    background-color: #222123;
    color: #f3f1ed;
    font-weight: 600;
}

#SidebarFooter {
    border-top: 1px solid #222222;
    background: transparent;
}

/* 21st.dev Server Card Device Rows */
#DeviceListWrap {
    background-color: transparent;
}

#DeviceRow {
    background-color: #161517;
    border: 1px solid #222222;
    border-radius: 12px;
}

#DeviceRow:hover {
    background-color: #1b1a1d;
    border-color: #333333;
}

#DeviceRowSelected {
    background-color: #1b1919;
    border: 1px solid #e78a53;
    border-radius: 12px;
}

QLabel.DeviceName {
    font-size: 14px;
    font-weight: 600;
    color: #f0eeea;
    background: transparent;
}

QLabel.DeviceMeta {
    font-size: 12px;
    color: #888888;
    background: transparent;
}

QLabel.SpecKey {
    font-size: 10px;
    font-weight: 600;
    color: #777777;
    letter-spacing: 0.8px;
    background: transparent;
}

QLabel.SpecVal {
    font-size: 13px;
    font-weight: 500;
    color: #e0deda;
    font-family: "Fira Code", "Cascadia Mono", "DejaVu Sans Mono", monospace;
    background: transparent;
}

QFrame.Panel {
    background-color: #161517;
    border: 1px solid #222222;
    border-radius: 12px;
}

QFrame.QuietStrip {
    background-color: #121212;
    border-top: 1px solid #222222;
}

QFrame.HairlineDivider {
    background-color: #222222;
    max-height: 1px;
    min-height: 1px;
}

/* Emulator Right Tool Strip */
#ToolStrip {
    background-color: #121212;
    border-left: 1px solid #222222;
}

QToolButton.RailBtn {
    background-color: transparent;
    border: 1px solid transparent;
    border-radius: 8px;
    padding: 6px;
}

QToolButton.RailBtn:hover {
    background-color: #1e1d1f;
}

QToolButton.RailBtn:checked {
    background-color: #2a221d;
    border-color: #e78a53;
}

#ToolDrawer {
    background-color: #151416;
    border-left: 1px solid #222222;
}

#PhoneScreen {
    background-color: #0e0d0f;
    border-radius: 20px;
}

#NavDock {
    background-color: #161517;
    border: 1px solid #282628;
    border-radius: 14px;
}

/* Typography */
QLabel.PageTitle {
    font-size: 22px;
    font-weight: 650;
    color: #f3f1ed;
    letter-spacing: -0.3px;
    background: transparent;
}

QLabel.SectionTitle {
    font-size: 13px;
    font-weight: 600;
    color: #e2e0dc;
    background: transparent;
}

QLabel.Muted {
    color: #888888;
    font-size: 12px;
    background: transparent;
}

QLabel.MetricValue {
    font-size: 22px;
    font-weight: 600;
    color: #f0eeea;
    font-family: "Fira Code", "Cascadia Mono", "DejaVu Sans Mono", monospace;
    background: transparent;
}

QLabel.Mono {
    font-family: "Fira Code", "Cascadia Mono", "DejaVu Sans Mono", monospace;
    font-size: 11px;
    color: #c1c1c1;
    background: transparent;
}

/* Semantic Status Pills */
QLabel.PillOk {
    color: #7cc4b2;
    background-color: rgba(95, 135, 135, 45);
    border-radius: 10px;
    padding: 2px 9px;
    font-size: 11px;
    font-weight: 600;
}

QLabel.PillWarn {
    color: #fbcb97;
    background-color: rgba(231, 138, 83, 38);
    border-radius: 10px;
    padding: 2px 9px;
    font-size: 11px;
    font-weight: 600;
}

QLabel.PillErr {
    color: #f08a8a;
    background-color: rgba(224, 93, 93, 38);
    border-radius: 10px;
    padding: 2px 9px;
    font-size: 11px;
    font-weight: 600;
}

QLabel.PillInfo {
    color: #e78a53;
    background-color: rgba(231, 138, 83, 30);
    border-radius: 10px;
    padding: 2px 9px;
    font-size: 11px;
    font-weight: 600;
}

QLabel.PillNeutral {
    color: #999999;
    background-color: #222222;
    border-radius: 10px;
    padding: 2px 9px;
    font-size: 11px;
    font-weight: 600;
}

/* Pearl Buttons — tactile specular rim + subtle vertical pearl sheen */
QPushButton {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
        stop:0 #2B292D, stop:0.5 #232125, stop:1 #1B1A1D);
    color: #E8E6E2;
    border-top: 1px solid #434047;
    border-left: 1px solid #323036;
    border-right: 1px solid #323036;
    border-bottom: 1px solid #181719;
    border-radius: 9px;
    padding: 6px 14px;
    font-size: 12px;
    font-weight: 550;
}

QPushButton:hover {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
        stop:0 #353338, stop:0.5 #2B292E, stop:1 #222024);
    border-top-color: #545159;
    color: #FFFFFF;
}

QPushButton:pressed {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
        stop:0 #181719, stop:1 #212023);
    border-top-color: #242226;
    border-bottom-color: #36343A;
}

QPushButton:disabled {
    color: #555357;
    background: #171618;
    border: 1px solid #222124;
}

QPushButton.Primary {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
        stop:0 #FFFFFF, stop:0.45 #F3EFEA, stop:1 #DDD7CE);
    border-top: 1px solid #FFFFFF;
    border-left: 1px solid #E5DFD7;
    border-right: 1px solid #E5DFD7;
    border-bottom: 1px solid #B8B0A5;
    color: #141315;
    font-weight: 650;
}

QPushButton.Primary:hover {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
        stop:0 #FFFFFF, stop:0.55 #F9F6F2, stop:1 #E8E2DA);
    border-bottom-color: #C7BFB4;
    color: #0B0A0C;
}

QPushButton.Primary:pressed {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
        stop:0 #D8D2C9, stop:1 #EAE5DD);
    border-top-color: #BDB6AC;
    border-bottom-color: #FFFFFF;
}

QPushButton.Primary:disabled {
    background: #2C2A2E;
    border: 1px solid #353338;
    color: #6E6B70;
}

QPushButton.Accent {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
        stop:0 #F6AE7E, stop:0.5 #E78A53, stop:1 #C96B36);
    border-top: 1px solid #FAD0B3;
    border-left: 1px solid #E78A53;
    border-right: 1px solid #E78A53;
    border-bottom: 1px solid #964C23;
    color: #121113;
    font-weight: 650;
}

QPushButton.Accent:hover {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
        stop:0 #FABF97, stop:0.5 #EE9660, stop:1 #D57640);
}

QPushButton.Danger {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
        stop:0 rgba(235, 110, 110, 48), stop:1 rgba(180, 60, 60, 36));
    border-top: 1px solid rgba(255, 155, 155, 115);
    border-left: 1px solid rgba(224, 93, 93, 80);
    border-right: 1px solid rgba(224, 93, 93, 80);
    border-bottom: 1px solid rgba(110, 35, 35, 120);
    color: #F6A4A4;
    font-weight: 600;
}

QPushButton.Danger:hover {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
        stop:0 rgba(240, 120, 120, 72), stop:1 rgba(190, 68, 68, 52));
}

QPushButton.Danger:disabled {
    background: #171618;
    border: 1px solid #222222;
    color: #555555;
}

QPushButton.Ghost {
    background: transparent;
    border: 1px solid transparent;
    color: #9A989D;
    padding: 5px 9px;
}

QPushButton.Ghost:hover {
    background: qlineargradient(x1:0, y1:0, x2:0, y2:1,
        stop:0 #262428, stop:1 #1E1D20);
    border-top: 1px solid #3A383E;
    color: #F3F1ED;
}

/* Inputs */
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit {
    background-color: #0e0d0f;
    color: #e4e2de;
    border: 1px solid #262528;
    border-radius: 8px;
    padding: 6px 10px;
}

QLineEdit:hover, QSpinBox:hover, QDoubleSpinBox:hover, QComboBox:hover {
    border-color: #3a383d;
}

QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus {
    border-color: #e78a53;
}

QComboBox::drop-down {
    border: none;
    width: 22px;
}

QPlainTextEdit {
    font-family: "Fira Code", "Cascadia Mono", "DejaVu Sans Mono", monospace;
    font-size: 11px;
    background-color: #0e0d0f;
}

/* Tables */
QTableWidget {
    background-color: transparent;
    border: none;
    gridline-color: transparent;
    alternate-background-color: rgba(255, 255, 255, 4);
    outline: none;
}

QTableWidget::item {
    padding: 8px 10px;
    border-bottom: 1px solid #222222;
}

QTableWidget::item:selected {
    background-color: #222123;
    color: #f3f1ed;
}

QHeaderView::section {
    background-color: transparent;
    color: #777777;
    border: none;
    border-bottom: 1px solid #222222;
    padding: 8px 10px;
    font-size: 11px;
    font-weight: 600;
    text-transform: uppercase;
}

/* Sliders & Progress */
QSlider::groove:horizontal {
    height: 4px;
    background: #222222;
    border-radius: 2px;
}

QSlider::sub-page:horizontal {
    background: #e78a53;
    border-radius: 2px;
}

QSlider::handle:horizontal {
    background: #f3f1ed;
    width: 14px;
    height: 14px;
    margin: -5px 0;
    border-radius: 7px;
}

QProgressBar {
    background-color: #222222;
    border: none;
    border-radius: 4px;
    text-align: center;
    height: 8px;
    color: transparent;
}

QProgressBar::chunk {
    background-color: #e78a53;
    border-radius: 4px;
}

/* Scrollbars */
QScrollBar:vertical {
    background: transparent;
    width: 8px;
}

QScrollBar::handle:vertical {
    background: #2d2c30;
    border-radius: 4px;
    min-height: 28px;
}

QScrollBar::handle:vertical:hover {
    background: #424046;
}

QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0px;
}

QScrollBar:horizontal {
    background: transparent;
    height: 8px;
}

QScrollBar::handle:horizontal {
    background: #2d2c30;
    border-radius: 4px;
    min-width: 28px;
}

QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
    width: 0px;
}

QToolTip {
    background-color: #1c1b1e;
    color: #f0eeea;
    border: 1px solid #333333;
    padding: 5px 9px;
    border-radius: 6px;
    font-size: 12px;
}
)";

} // namespace a2d::ui
