#pragma once

namespace a2d::ui {

inline constexpr const char* kDarkStylesheet = R"(
QWidget {
    background-color: #111317;
    color: #ECEFF4;
    font-family: "Adwaita Sans", "Fira Sans", "DejaVu Sans", sans-serif;
    font-size: 13px;
    selection-background-color: #E12D63;
    selection-color: #FFFFFF;
}

QMainWindow {
    background-color: #0B0D10;
}

/* Top Studio Header — ultra quiet, single hairline */
#TopBar {
    background-color: #0B0D10;
    border-bottom: 1px solid #1C1F26;
}

#TopBrand {
    color: #F6F7FA;
    font-size: 14px;
    font-weight: 700;
    letter-spacing: -0.1px;
    background: transparent;
}

#TopBreadcrumbSep {
    color: #464C59;
    font-size: 13px;
    background: transparent;
}

#ActiveDevicePill {
    color: #B4BAC6;
    font-size: 13px;
    font-weight: 500;
    background: transparent;
    padding: 0px 2px;
}

/* Left Navigation Rail — tonal separation, no cluttered boxes */
#Sidebar {
    background-color: #0B0D10;
    border-right: 1px solid #1C1F26;
}

QListWidget#NavList {
    background-color: transparent;
    border: none;
    outline: none;
    padding: 10px 8px;
}

QListWidget#NavList::item {
    color: #8890A0;
    padding: 8px 10px;
    border-radius: 7px;
    margin: 1px 0px;
    font-weight: 500;
    font-size: 13px;
}

QListWidget#NavList::item:hover {
    background-color: #14171D;
    color: #E2E6EE;
}

QListWidget#NavList::item:selected {
    background-color: #1A1E26;
    color: #FFFFFF;
    font-weight: 600;
}

#SidebarFooter {
    border-top: 1px solid #191C23;
    background: transparent;
}

/* Borderless Hairline Device Rows (OrbStack / Genymotion 3 style) */
#DeviceListWrap {
    background-color: transparent;
}

#DeviceRow {
    background-color: transparent;
    border-bottom: 1px solid #1B1E25;
    border-radius: 8px;
}

#DeviceRow:hover {
    background-color: #161920;
}

#DeviceRowSelected {
    background-color: #191C24;
    border-bottom: 1px solid #262A35;
    border-radius: 8px;
}

QLabel.DeviceName {
    font-size: 14px;
    font-weight: 600;
    color: #F4F6FA;
    background: transparent;
}

QLabel.DeviceMeta {
    font-size: 12px;
    color: #8F96A6;
    background: transparent;
}

QLabel.DeviceSpec {
    font-size: 11px;
    color: #6B7282;
    font-family: "Fira Code", "Cascadia Mono", "DejaVu Sans Mono", monospace;
    background: transparent;
}

/* Minimal Tonal Panels — NO nested 1px box soup */
QFrame.Panel {
    background-color: #161920;
    border: 1px solid #21252E;
    border-radius: 10px;
}

QFrame.QuietStrip {
    background-color: #0E1014;
    border-top: 1px solid #1C1F26;
}

QFrame.HairlineDivider {
    background-color: #1C1F26;
    max-height: 1px;
    min-height: 1px;
}

/* Emulator Right Tool Strip */
#ToolStrip {
    background-color: #0B0D10;
    border-left: 1px solid #1C1F26;
}

QToolButton.RailBtn {
    background-color: transparent;
    border: 1px solid transparent;
    border-radius: 7px;
    padding: 6px;
}

QToolButton.RailBtn:hover {
    background-color: #171A21;
}

QToolButton.RailBtn:checked {
    background-color: #212530;
    border-color: #343A4A;
}

#ToolDrawer {
    background-color: #12151A;
    border-left: 1px solid #1F232C;
}

#PhoneScreen {
    background-color: #0C0E12;
    border-radius: 20px;
}

#NavDock {
    background-color: #161920;
    border: 1px solid #242832;
    border-radius: 16px;
}

/* Typography */
QLabel.PageTitle {
    font-size: 22px;
    font-weight: 650;
    color: #F6F8FB;
    letter-spacing: -0.3px;
    background: transparent;
}

QLabel.SectionTitle {
    font-size: 13px;
    font-weight: 600;
    color: #DDE2EC;
    background: transparent;
}

QLabel.Muted {
    color: #848C9C;
    font-size: 12px;
    background: transparent;
}

QLabel.MetricValue {
    font-size: 24px;
    font-weight: 600;
    color: #F6F8FB;
    font-family: "Fira Code", "Cascadia Mono", "DejaVu Sans Mono", monospace;
    background: transparent;
}

QLabel.Mono {
    font-family: "Fira Code", "Cascadia Mono", "DejaVu Sans Mono", monospace;
    font-size: 11px;
    color: #B9C0CE;
    background: transparent;
}

/* Subtle Semantic Status Pills (restrained alpha tints) */
QLabel.PillOk {
    color: #4ADE80;
    background-color: rgba(34, 197, 94, 24);
    border-radius: 9px;
    padding: 2px 9px;
    font-size: 11px;
    font-weight: 600;
}

QLabel.PillWarn {
    color: #FBBF24;
    background-color: rgba(245, 158, 11, 24);
    border-radius: 9px;
    padding: 2px 9px;
    font-size: 11px;
    font-weight: 600;
}

QLabel.PillErr {
    color: #F87171;
    background-color: rgba(239, 68, 68, 24);
    border-radius: 9px;
    padding: 2px 9px;
    font-size: 11px;
    font-weight: 600;
}

QLabel.PillInfo {
    color: #F472B6;
    background-color: rgba(225, 45, 99, 28);
    border-radius: 9px;
    padding: 2px 9px;
    font-size: 11px;
    font-weight: 600;
}

QLabel.PillNeutral {
    color: #8E95A5;
    background-color: #1B1E26;
    border-radius: 9px;
    padding: 2px 9px;
    font-size: 11px;
    font-weight: 600;
}

/* Buttons — Linear/Vercel alabaster primary CTA, understated secondaries */
QPushButton {
    background-color: #1D2129;
    color: #E2E6EE;
    border: 1px solid #2A2F3B;
    border-radius: 7px;
    padding: 5px 12px;
    font-size: 12px;
    font-weight: 500;
}

QPushButton:hover {
    background-color: #252A34;
    border-color: #363C4B;
}

QPushButton:pressed {
    background-color: #181B22;
}

QPushButton:disabled {
    color: #555C6B;
    background-color: #15181E;
    border-color: #1E2129;
}

QPushButton.Primary {
    background-color: #F3F5F8;
    border: 1px solid #F3F5F8;
    color: #0D0F13;
    font-weight: 600;
}

QPushButton.Primary:hover {
    background-color: #FFFFFF;
    border-color: #FFFFFF;
}

QPushButton.Primary:disabled {
    background-color: #2B2F39;
    border-color: #2B2F39;
    color: #6B7280;
}

QPushButton.Accent {
    background-color: #E12D63;
    border: 1px solid #E12D63;
    color: #FFFFFF;
    font-weight: 600;
}

QPushButton.Accent:hover {
    background-color: #EC3A70;
    border-color: #EC3A70;
}

QPushButton.Danger {
    background-color: rgba(239, 68, 68, 30);
    border: 1px solid rgba(239, 68, 68, 80);
    color: #F87171;
    font-weight: 600;
}

QPushButton.Danger:hover {
    background-color: rgba(239, 68, 68, 55);
}

QPushButton.Danger:disabled {
    background-color: #16181E;
    border-color: #222630;
    color: #555C6B;
}

QPushButton.Ghost {
    background-color: transparent;
    border: 1px solid transparent;
    color: #9AA2B2;
    padding: 5px 8px;
}

QPushButton.Ghost:hover {
    background-color: #1A1E26;
    color: #F3F5F8;
}

/* Inputs — clean recessed wells */
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit {
    background-color: #0C0E12;
    color: #ECEFF4;
    border: 1px solid #222630;
    border-radius: 7px;
    padding: 6px 10px;
}

QLineEdit:hover, QSpinBox:hover, QDoubleSpinBox:hover, QComboBox:hover {
    border-color: #303645;
}

QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus {
    border-color: #E12D63;
}

QComboBox::drop-down {
    border: none;
    width: 22px;
}

QPlainTextEdit {
    font-family: "Fira Code", "Cascadia Mono", "DejaVu Sans Mono", monospace;
    font-size: 11px;
    background-color: #0C0E12;
}

/* Tables — borderless hairline rows, no heavy gridlines */
QTableWidget {
    background-color: transparent;
    border: none;
    gridline-color: transparent;
    alternate-background-color: rgba(255, 255, 255, 4);
    outline: none;
}

QTableWidget::item {
    padding: 8px 10px;
    border-bottom: 1px solid #1B1E26;
}

QTableWidget::item:selected {
    background-color: #191D26;
    color: #FFFFFF;
}

QHeaderView::section {
    background-color: transparent;
    color: #6E7687;
    border: none;
    border-bottom: 1px solid #222630;
    padding: 8px 10px;
    font-size: 11px;
    font-weight: 600;
    text-transform: uppercase;
}

/* Sliders & Progress */
QSlider::groove:horizontal {
    height: 4px;
    background: #232732;
    border-radius: 2px;
}

QSlider::sub-page:horizontal {
    background: #E12D63;
    border-radius: 2px;
}

QSlider::handle:horizontal {
    background: #F6F8FB;
    width: 14px;
    height: 14px;
    margin: -5px 0;
    border-radius: 7px;
}

QProgressBar {
    background-color: #1B1E26;
    border: none;
    border-radius: 4px;
    text-align: center;
    height: 10px;
    color: transparent;
}

QProgressBar::chunk {
    background-color: #E12D63;
    border-radius: 4px;
}

/* Scrollbars — ultra minimal */
QScrollBar:vertical {
    background: transparent;
    width: 8px;
}

QScrollBar::handle:vertical {
    background: #252A35;
    border-radius: 4px;
    min-height: 28px;
}

QScrollBar::handle:vertical:hover {
    background: #363C4B;
}

QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0px;
}

QScrollBar:horizontal {
    background: transparent;
    height: 8px;
}

QScrollBar::handle:horizontal {
    background: #252A35;
    border-radius: 4px;
    min-width: 28px;
}

QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
    width: 0px;
}

QToolTip {
    background-color: #1E222B;
    color: #F3F5F8;
    border: 1px solid #303645;
    padding: 5px 9px;
    border-radius: 6px;
    font-size: 12px;
}
)";

} // namespace a2d::ui
