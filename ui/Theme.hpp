#pragma once

namespace a2d::ui {

inline constexpr const char* kDarkStylesheet = R"(
QWidget {
    background-color: #13161B;
    color: #E6EAF0;
    font-family: "Inter", "Cantarell", "Noto Sans", "Segoe UI", sans-serif;
    font-size: 13px;
    selection-background-color: #2563EB;
    selection-color: #FFFFFF;
}

QMainWindow {
    background-color: #13161B;
}

/* Top Studio Toolbar */
#TopBar {
    background-color: #0E1115;
    border-bottom: 1px solid #222731;
}

#TopBrand {
    color: #F3F6FA;
    font-size: 15px;
    font-weight: 700;
    letter-spacing: 0.2px;
    background: transparent;
}

#ActiveDevicePill {
    background-color: #181C24;
    border: 1px solid #272D38;
    border-radius: 6px;
    padding: 3px 9px;
    color: #D7DEE9;
    font-size: 12px;
    font-weight: 600;
}

#TopMetric {
    color: #8F9AAD;
    font-size: 11px;
    font-family: "JetBrains Mono", "Cascadia Mono", "Fira Code", monospace;
    background: transparent;
}

/* Left Navigation Rail */
#Sidebar {
    background-color: #0E1115;
    border-right: 1px solid #222731;
}

QListWidget#NavList {
    background-color: transparent;
    border: none;
    outline: none;
    padding: 8px 6px;
}

QListWidget#NavList::item {
    color: #96A0B2;
    padding: 9px 10px;
    border-radius: 6px;
    margin: 2px 0px;
    font-weight: 500;
}

QListWidget#NavList::item:hover {
    background-color: #171B22;
    color: #E6EAF0;
}

QListWidget#NavList::item:selected {
    background-color: #1E2531;
    color: #FFFFFF;
    font-weight: 600;
}

#SidebarFooter {
    border-top: 1px solid #1E232C;
    background: transparent;
}

/* Emulator Right Tool Strip (Genymotion hardware rail) */
#ToolStrip {
    background-color: #0E1115;
    border-left: 1px solid #222731;
}

QToolButton.RailBtn {
    background-color: transparent;
    border: 1px solid transparent;
    border-radius: 6px;
    padding: 6px;
}

QToolButton.RailBtn:hover {
    background-color: #1A1F28;
    border-color: #2A313E;
}

QToolButton.RailBtn:checked {
    background-color: #1E2A3D;
    border-color: #356AC3;
}

#ToolDrawer {
    background-color: #171B22;
    border-left: 1px solid #262C36;
}

#DeviceStage {
    background-color: #0F1216;
    border: 1px solid #222731;
    border-radius: 8px;
}

#PhoneBezel {
    background-color: #0A0C0F;
    border: 2px solid #2B323F;
    border-radius: 24px;
}

#PhoneScreen {
    background-color: #141820;
    border: 1px solid #1F2530;
    border-radius: 16px;
}

#NavControlsBar {
    background-color: #171B22;
    border: 1px solid #252B36;
    border-radius: 8px;
}

/* Device Card */
QFrame.DeviceCard {
    background-color: #181C24;
    border: 1px solid #262C36;
    border-radius: 8px;
}

QFrame.DeviceCard:hover {
    background-color: #1C212B;
    border-color: #343D4D;
}

QFrame.DeviceCardActive {
    background-color: #1A2230;
    border: 1px solid #356AC3;
    border-radius: 8px;
}

QLabel.DeviceName {
    font-size: 14px;
    font-weight: 600;
    color: #F3F6FA;
    background: transparent;
}

/* Surfaces & Dividers */
QFrame.Surface {
    background-color: #181C24;
    border: 1px solid #262C36;
    border-radius: 8px;
}

QFrame.SubSurface {
    background-color: #141820;
    border: 1px solid #222832;
    border-radius: 6px;
}

QFrame.Separator {
    background-color: #222731;
    border: none;
    max-height: 1px;
    min-height: 1px;
}

/* Typography */
QLabel.PageTitle {
    font-size: 20px;
    font-weight: 600;
    color: #F3F6FA;
    background: transparent;
}

QLabel.SectionTitle {
    font-size: 13px;
    font-weight: 600;
    color: #D9E0EB;
    background: transparent;
}

QLabel.Muted {
    color: #8A94A6;
    font-size: 12px;
    background: transparent;
}

QLabel.MetricValue {
    font-size: 22px;
    font-weight: 600;
    color: #F3F6FA;
    font-family: "JetBrains Mono", "Cascadia Mono", "Fira Code", monospace;
    background: transparent;
}

QLabel.Mono {
    font-family: "JetBrains Mono", "Cascadia Mono", "Fira Code", monospace;
    font-size: 12px;
    color: #C9D2E0;
    background: transparent;
}

/* Semantic Status Pills */
QLabel.PillOk {
    color: #6EE7A0;
    background-color: #12281D;
    border: 1px solid #235038;
    border-radius: 10px;
    padding: 2px 9px;
    font-size: 11px;
    font-weight: 600;
}

QLabel.PillWarn {
    color: #F3C46B;
    background-color: #2B2112;
    border: 1px solid #57401F;
    border-radius: 10px;
    padding: 2px 9px;
    font-size: 11px;
    font-weight: 600;
}

QLabel.PillErr {
    color: #F48A8A;
    background-color: #2E1719;
    border: 1px solid #5D292C;
    border-radius: 10px;
    padding: 2px 9px;
    font-size: 11px;
    font-weight: 600;
}

QLabel.PillInfo {
    color: #80B3FF;
    background-color: #142238;
    border: 1px solid #274775;
    border-radius: 10px;
    padding: 2px 9px;
    font-size: 11px;
    font-weight: 600;
}

QLabel.PillNeutral {
    color: #9AA4B5;
    background-color: #1A1E26;
    border: 1px solid #2B323E;
    border-radius: 10px;
    padding: 2px 9px;
    font-size: 11px;
    font-weight: 600;
}

/* Buttons */
QPushButton {
    background-color: #20252F;
    color: #E6EAF0;
    border: 1px solid #2E3542;
    border-radius: 6px;
    padding: 5px 11px;
    font-weight: 500;
    font-size: 12px;
}

QPushButton:hover {
    background-color: #282F3C;
    border-color: #3E4759;
}

QPushButton:pressed {
    background-color: #1A1F27;
}

QPushButton:disabled {
    color: #5C6575;
    background-color: #171B22;
    border-color: #222730;
}

QPushButton.Primary {
    background-color: #2F7CF6;
    border-color: #3B86FA;
    color: #FFFFFF;
    font-weight: 600;
}

QPushButton.Primary:hover {
    background-color: #3B86FA;
}

QPushButton.Primary:disabled {
    background-color: #1C2D49;
    border-color: #24385A;
    color: #6B82A8;
}

QPushButton.Danger {
    background-color: #9B3136;
    border-color: #B43B41;
    color: #FFFFFF;
    font-weight: 600;
}

QPushButton.Danger:hover {
    background-color: #B43B41;
}

QPushButton.Danger:disabled {
    background-color: #2A1B1D;
    border-color: #3A2527;
    color: #7D5B5E;
}

QPushButton.Ghost {
    background-color: transparent;
    border: 1px solid transparent;
    padding: 5px 8px;
}

QPushButton.Ghost:hover {
    background-color: #1E232D;
    border-color: #2C3340;
}

/* Inputs */
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit {
    background-color: #101318;
    color: #E6EAF0;
    border: 1px solid #2A303C;
    border-radius: 6px;
    padding: 6px 9px;
}

QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus {
    border-color: #3B82F6;
}

QPlainTextEdit {
    font-family: "JetBrains Mono", "Cascadia Mono", "Fira Code", monospace;
    font-size: 12px;
}

/* Tables */
QTableWidget {
    background-color: #15181F;
    border: 1px solid #252B36;
    border-radius: 7px;
    gridline-color: #1F242E;
    alternate-background-color: #181C24;
    outline: none;
}

QTableWidget::item {
    padding: 6px 8px;
    border: none;
}

QTableWidget::item:selected {
    background-color: #1E2E4A;
    color: #FFFFFF;
}

QHeaderView::section {
    background-color: #101318;
    color: #9AA4B5;
    border: none;
    border-bottom: 1px solid #252B36;
    padding: 8px 10px;
    font-size: 11px;
    font-weight: 600;
    text-transform: uppercase;
}

/* Sliders & Progress */
QSlider::groove:horizontal {
    height: 4px;
    background: #252B36;
    border-radius: 2px;
}

QSlider::sub-page:horizontal {
    background: #2F7CF6;
    border-radius: 2px;
}

QSlider::handle:horizontal {
    background: #E6EAF0;
    width: 14px;
    height: 14px;
    margin: -5px 0;
    border-radius: 7px;
    border: 1px solid #2F7CF6;
}

QProgressBar {
    background-color: #1A1F28;
    border: 1px solid #272D38;
    border-radius: 5px;
    text-align: center;
    height: 18px;
    color: #E6EAF0;
    font-size: 11px;
    font-weight: 600;
}

QProgressBar::chunk {
    background-color: #2F7CF6;
    border-radius: 4px;
}

QCheckBox {
    spacing: 8px;
    background: transparent;
}

QCheckBox::indicator {
    width: 15px;
    height: 15px;
    border-radius: 4px;
    border: 1px solid #353D4D;
    background-color: #101318;
}

QCheckBox::indicator:checked {
    background-color: #2F7CF6;
    border-color: #3B86FA;
}

/* Scrollbars */
QScrollBar:vertical {
    background: #0E1115;
    width: 10px;
}

QScrollBar::handle:vertical {
    background: #2A303C;
    border-radius: 5px;
    min-height: 28px;
}

QScrollBar::handle:vertical:hover {
    background: #3A4354;
}

QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0px;
}

QScrollBar:horizontal {
    background: #0E1115;
    height: 10px;
}

QScrollBar::handle:horizontal {
    background: #2A303C;
    border-radius: 5px;
    min-width: 28px;
}

QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
    width: 0px;
}

/* Tooltips */
QToolTip {
    background-color: #1C212B;
    color: #E6EAF0;
    border: 1px solid #303848;
    padding: 4px 8px;
    border-radius: 4px;
    font-size: 12px;
}
)";

} // namespace a2d::ui
