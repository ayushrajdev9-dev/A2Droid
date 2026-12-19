#pragma once

namespace a2d::ui {

inline constexpr const char* kDarkStylesheet = R"(
QWidget {
    background-color: #121417;
    color: #E2E6EC;
    font-family: "Inter", "Segoe UI", "Noto Sans", sans-serif;
    font-size: 13px;
}

QMainWindow {
    background-color: #121417;
}

#Sidebar {
    background-color: #171A1F;
    border-right: 1px solid #262B33;
}

#BrandTitle {
    color: #F2F5F9;
    font-size: 16px;
    font-weight: 700;
    letter-spacing: 0.5px;
    background: transparent;
}

#BrandSubtitle {
    color: #8490A0;
    font-size: 11px;
    background: transparent;
}

QListWidget#NavList {
    background-color: transparent;
    border: none;
    outline: none;
    padding: 4px;
}

QListWidget#NavList::item {
    color: #A5B0C0;
    padding: 9px 12px;
    border-radius: 5px;
    margin: 2px 0px;
}

QListWidget#NavList::item:hover {
    background-color: #20252C;
    color: #E2E6EC;
}

QListWidget#NavList::item:selected {
    background-color: #262E3A;
    color: #FFFFFF;
    font-weight: 600;
}

QFrame.Card {
    background-color: #181C22;
    border: 1px solid #262B33;
    border-radius: 6px;
}

QLabel.PageTitle {
    font-size: 18px;
    font-weight: 600;
    color: #F2F5F9;
    background: transparent;
}

QLabel.SectionTitle {
    font-size: 13px;
    font-weight: 600;
    color: #CFD6E0;
    background: transparent;
}

QLabel.Muted {
    color: #8B95A5;
    background: transparent;
}

QLabel.MetricValue {
    font-size: 20px;
    font-weight: 600;
    color: #F2F5F9;
    background: transparent;
}

QLabel.BadgeOk {
    color: #6AD293;
    background-color: #182D22;
    border: 1px solid #29523B;
    border-radius: 4px;
    padding: 2px 8px;
    font-size: 11px;
    font-weight: 600;
}

QLabel.BadgeWarn {
    color: #E6B45B;
    background-color: #2F2516;
    border: 1px solid #594321;
    border-radius: 4px;
    padding: 2px 8px;
    font-size: 11px;
    font-weight: 600;
}

QLabel.BadgeErr {
    color: #EB7B7B;
    background-color: #311B1C;
    border: 1px solid #5B2A2C;
    border-radius: 4px;
    padding: 2px 8px;
    font-size: 11px;
    font-weight: 600;
}

QPushButton {
    background-color: #232830;
    color: #E2E6EC;
    border: 1px solid #323944;
    border-radius: 5px;
    padding: 6px 14px;
    font-weight: 500;
}

QPushButton:hover {
    background-color: #2C333D;
    border-color: #414A58;
}

QPushButton:pressed {
    background-color: #1D2228;
}

QPushButton:disabled {
    color: #5C6573;
    background-color: #1A1E24;
    border-color: #242930;
}

QPushButton.Primary {
    background-color: #2D6FCD;
    border-color: #387CE0;
    color: #FFFFFF;
}

QPushButton.Primary:hover {
    background-color: #387CE0;
}

QPushButton.Danger {
    background-color: #8C3333;
    border-color: #A63E3E;
    color: #FFFFFF;
}

QPushButton.Danger:hover {
    background-color: #A63E3E;
}

QLineEdit, QSpinBox, QComboBox, QPlainTextEdit {
    background-color: #121417;
    color: #E2E6EC;
    border: 1px solid #2C323B;
    border-radius: 4px;
    padding: 5px 8px;
}

QPlainTextEdit {
    font-family: "JetBrains Mono", "Cascadia Mono", "Fira Code", monospace;
    font-size: 12px;
}

QTableWidget {
    background-color: #15181D;
    border: 1px solid #262B33;
    border-radius: 4px;
    gridline-color: #22272E;
    alternate-background-color: #181C22;
}

QHeaderView::section {
    background-color: #1C2027;
    color: #AEB7C4;
    border: none;
    border-bottom: 1px solid #2C323B;
    padding: 6px 8px;
    font-weight: 600;
}

QProgressBar {
    background-color: #1D2229;
    border: 1px solid #2C323B;
    border-radius: 4px;
    text-align: center;
    height: 16px;
    color: #E2E6EC;
    font-size: 11px;
}

QProgressBar::chunk {
    background-color: #3A7BD5;
    border-radius: 3px;
}

QScrollBar:vertical {
    background: #121417;
    width: 10px;
}

QScrollBar::handle:vertical {
    background: #2C323B;
    border-radius: 4px;
    min-height: 24px;
}

QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0px;
}
)";

} // namespace a2d::ui
