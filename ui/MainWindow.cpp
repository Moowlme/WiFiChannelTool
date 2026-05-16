#include "MainWindow.h"

#include <QApplication>
#include <QDateTime>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QMessageBox>
#include <QPainter>
#include <QSplitter>
#include <QStatusBar>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <fstream>
#include <cmath>

namespace {

QString qs(const std::string& value) {
    return QString::fromStdString(value);
}

std::string ss(const QString& value) {
    return value.trimmed().toStdString();
}

QString bandLabel(const wifi::Network& network) {
    const int freq = network.frequencyMHz > 0 ? network.frequencyMHz : wifi::channelToFrequencyMHz(network.channel);
    return qs(wifi::bandName(wifi::bandFromFrequency(freq)));
}

QString routerSummary(const wifi::RouterStatus& status) {
    if (!status.hasFiveGHzRadio) {
        return "No 5 GHz radio found.";
    }

    const auto& radio = status.fiveGHzRadio;
    return QString("5 GHz: section=%1, channel=%2, country=%3, htmode=%4, BSSID=%5")
        .arg(qs(radio.section))
        .arg(qs(radio.channel.empty() ? "-" : radio.channel))
        .arg(qs(radio.country.empty() ? "-" : radio.country))
        .arg(qs(radio.htmode.empty() ? "-" : radio.htmode))
        .arg(status.managedFiveGHzBssids.empty() ? "-" : qs(status.managedFiveGHzBssids.front()));
}

void setTableText(QTableWidget* table, int row, int column, const QString& text) {
    auto* item = new QTableWidgetItem(text);
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    table->setItem(row, column, item);
}

int normalizedWidth(int widthMHz) {
    if (widthMHz >= 160) return 160;
    if (widthMHz >= 80) return 80;
    if (widthMHz >= 40) return 40;
    return 20;
}

int inferCenterChannel(int primaryChannel, int widthMHz) {
    if (widthMHz >= 80) {
        if (primaryChannel >= 36 && primaryChannel <= 48) return 42;
        if (primaryChannel >= 52 && primaryChannel <= 64) return 58;
        if (primaryChannel >= 100 && primaryChannel <= 112) return 106;
        if (primaryChannel >= 116 && primaryChannel <= 128) return 122;
        if (primaryChannel >= 132 && primaryChannel <= 144) return 138;
        if (primaryChannel >= 149 && primaryChannel <= 161) return 155;
    }
    if (widthMHz >= 40) {
        if (primaryChannel == 36 || primaryChannel == 40) return 38;
        if (primaryChannel == 44 || primaryChannel == 48) return 46;
        if (primaryChannel == 52 || primaryChannel == 56) return 54;
        if (primaryChannel == 60 || primaryChannel == 64) return 62;
        if (primaryChannel == 100 || primaryChannel == 104) return 102;
        if (primaryChannel == 108 || primaryChannel == 112) return 110;
        if (primaryChannel == 116 || primaryChannel == 120) return 118;
        if (primaryChannel == 124 || primaryChannel == 128) return 126;
        if (primaryChannel == 132 || primaryChannel == 136) return 134;
        if (primaryChannel == 140 || primaryChannel == 144) return 142;
        if (primaryChannel == 149 || primaryChannel == 153) return 151;
        if (primaryChannel == 157 || primaryChannel == 161) return 159;
    }
    return primaryChannel;
}

} // namespace

ScoreChart::ScoreChart(QWidget* parent)
    : QWidget(parent) {
    setMinimumHeight(220);
}

void ScoreChart::setScores(std::vector<wifi::ChannelScore> scores) {
    scores_ = std::move(scores);
    update();
}

void ScoreChart::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), QColor("#f7f8fa"));

    if (scores_.empty()) {
        painter.setPen(QColor("#6b7280"));
        painter.drawText(rect(), Qt::AlignCenter, "No score data");
        return;
    }

    const int left = 92;
    const int right = 26;
    const int top = 18;
    const int rowHeight = 30;
    const int barMaxWidth = std::max(20, width() - left - right);
    const int visibleRows = std::min<int>(scores_.size(), 6);

    QFont labelFont = painter.font();
    labelFont.setPointSize(9);
    painter.setFont(labelFont);

    for (int i = 0; i < visibleRows; ++i) {
        const auto& score = scores_[i];
        const int y = top + i * rowHeight;
        const int barWidth = static_cast<int>(barMaxWidth * std::clamp(score.score, 0.0, 100.0) / 100.0);
        const QColor color = score.block.dfs ? QColor("#f59e0b") : QColor("#2563eb");

        painter.setPen(QColor("#111827"));
        painter.drawText(12, y + 20, QString("Ch %1").arg(score.block.primaryChannel));

        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor("#e5e7eb"));
        painter.drawRoundedRect(left, y + 5, barMaxWidth, 16, 4, 4);
        painter.setBrush(color);
        painter.drawRoundedRect(left, y + 5, barWidth, 16, 4, 4);

        painter.setPen(QColor("#111827"));
        painter.drawText(left + barMaxWidth - 56, y + 19, QString::number(score.score, 'f', 1));
    }
}

OccupancyChart::OccupancyChart(QWidget* parent)
    : QWidget(parent) {
    setMinimumHeight(260);
}

void OccupancyChart::setData(wifi::ScanResult scan, std::vector<wifi::ChannelScore> scores) {
    scan_ = std::move(scan);
    scores_ = std::move(scores);
    update();
}

void OccupancyChart::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), QColor("#f7f8fa"));

    const int left = 56;
    const int right = 22;
    const int top = 24;
    const int bottom = 34;
    const int plotWidth = std::max(1, width() - left - right);
    const int plotHeight = std::max(1, height() - top - bottom);
    const int minMHz = 5150;
    const int maxMHz = 5850;

    auto xForMHz = [&](int mhz) {
        const double t = static_cast<double>(mhz - minMHz) / static_cast<double>(maxMHz - minMHz);
        return left + static_cast<int>(std::round(std::clamp(t, 0.0, 1.0) * plotWidth));
    };

    painter.setPen(QColor("#d1d5db"));
    painter.drawRect(left, top, plotWidth, plotHeight);

    for (const auto& score : scores_) {
        if (score.block.centerFrequencyMHz <= 0 || score.block.widthMHz <= 0) {
            continue;
        }
        const int blockLow = score.block.centerFrequencyMHz - score.block.widthMHz / 2;
        const int blockHigh = score.block.centerFrequencyMHz + score.block.widthMHz / 2;
        QRect blockRect(
            xForMHz(blockLow),
            top + 1,
            std::max(2, xForMHz(blockHigh) - xForMHz(blockLow)),
            plotHeight - 2);

        QColor fill = score.block.dfs ? QColor(245, 158, 11, 22) : QColor(37, 99, 235, 18);
        if (!scores_.empty() && score.block.primaryChannel == scores_.front().block.primaryChannel) {
            fill = QColor(37, 99, 235, 34);
            painter.setPen(QPen(QColor("#2563eb"), 2));
        } else {
            painter.setPen(Qt::NoPen);
        }
        painter.fillRect(blockRect, fill);
        if (!scores_.empty() && score.block.primaryChannel == scores_.front().block.primaryChannel) {
            painter.drawRect(blockRect.adjusted(1, 1, -1, -1));
        }

        painter.setPen(QColor("#6b7280"));
        painter.drawText(blockRect.adjusted(4, 2, -4, -2), Qt::AlignTop | Qt::AlignLeft,
            QString("Ch %1").arg(score.block.primaryChannel));
    }

    std::vector<wifi::Network> networks;
    for (const auto& network : scan_.networks) {
        const int freq = network.frequencyMHz > 0 ? network.frequencyMHz : wifi::channelToFrequencyMHz(network.channel);
        if (wifi::bandFromFrequency(freq) == wifi::Band::GHz5) {
            networks.push_back(network);
        }
    }

    std::sort(networks.begin(), networks.end(), [](const wifi::Network& a, const wifi::Network& b) {
        if (a.channel != b.channel) {
            return a.channel < b.channel;
        }
        return a.signalDbm > b.signalDbm;
    });

    if (networks.empty()) {
        painter.setPen(QColor("#6b7280"));
        painter.drawText(QRect(left, top, plotWidth, plotHeight), Qt::AlignCenter, "No detected 5 GHz APs");
    } else {
        const int rowGap = 5;
        const int rowHeight = std::clamp((plotHeight - 18) / std::max<int>(1, networks.size()), 12, 24);
        int row = 0;
        for (const auto& network : networks) {
            const int channel = network.channel != 0 ? network.channel : wifi::frequencyToChannel(network.frequencyMHz);
            if (channel == 0) {
                continue;
            }

            const int widthMHz = normalizedWidth(network.widthMHz);
            const int centerMHz = wifi::channelToFrequencyMHz(inferCenterChannel(channel, widthMHz));
            const int lowMHz = centerMHz - widthMHz / 2;
            const int highMHz = centerMHz + widthMHz / 2;
            const int y = top + 28 + row * (rowHeight + rowGap);
            if (y + rowHeight > top + plotHeight - 4) {
                break;
            }

            const double strength = std::clamp((network.signalDbm + 90.0) / 45.0, 0.0, 1.0);
            QColor color;
            if (network.signalDbm >= -55) {
                color = QColor(220, 38, 38);
            } else if (network.signalDbm >= -70) {
                color = QColor(245, 158, 11);
            } else {
                color = QColor(16, 185, 129);
            }
            color.setAlpha(90 + static_cast<int>(120 * strength));

            QRect apRect(
                xForMHz(lowMHz),
                y,
                std::max(4, xForMHz(highMHz) - xForMHz(lowMHz)),
                rowHeight);
            painter.setPen(QPen(QColor("#ffffff"), 1));
            painter.setBrush(color);
            painter.drawRoundedRect(apRect, 4, 4);

            painter.setPen(QColor("#111827"));
            const QString label = QString("%1  Ch%2  %3 dBm")
                .arg(qs(network.ssid.empty() ? "<hidden>" : network.ssid))
                .arg(channel)
                .arg(network.signalDbm);
            painter.drawText(apRect.adjusted(6, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft, label);
            ++row;
        }
    }

    const std::vector<int> ticks = {36, 52, 100, 116, 132, 149, 161};
    painter.setPen(QColor("#6b7280"));
    for (const int ch : ticks) {
        const int x = xForMHz(wifi::channelToFrequencyMHz(ch));
        painter.drawLine(x, top + plotHeight, x, top + plotHeight + 5);
        painter.drawText(QRect(x - 24, top + plotHeight + 8, 48, 18), Qt::AlignCenter, QString::number(ch));
    }
    painter.drawText(8, top + plotHeight + 8, 44, 18, Qt::AlignRight | Qt::AlignVCenter, "Ch");

    painter.setPen(QColor("#374151"));
    painter.drawText(left, 4, plotWidth, 18, Qt::AlignLeft | Qt::AlignVCenter,
        "5 GHz occupancy: red=strong, amber=medium, green=weak; blue outline=recommendation");
}

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent) {
    buildUi();
    loadConfigToUi();
}

void MainWindow::buildUi() {
    auto* central = new QWidget(this);
    auto* root = new QVBoxLayout(central);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(10);

    auto* routerBox = new QGroupBox("Router connection");
    auto* routerForm = new QFormLayout(routerBox);
    hostEdit_ = new QLineEdit;
    userEdit_ = new QLineEdit;
    passwordEdit_ = new QLineEdit;
    hostKeyEdit_ = new QLineEdit;
    plinkEdit_ = new QLineEdit;
    countryEdit_ = new QLineEdit;
    sampleCheck_ = new QCheckBox("Use sample data instead of real Wi-Fi scan");
    passwordEdit_->setEchoMode(QLineEdit::Password);
    routerForm->addRow("Router IP", hostEdit_);
    routerForm->addRow("User", userEdit_);
    routerForm->addRow("Password", passwordEdit_);
    routerForm->addRow("SSH host key", hostKeyEdit_);
    routerForm->addRow("Plink path", plinkEdit_);
    routerForm->addRow("Country override", countryEdit_);
    routerForm->addRow("", sampleCheck_);

    auto* buttonRow = new QHBoxLayout;
    readRouterButton_ = new QPushButton("Read router");
    scanButton_ = new QPushButton("Scan and analyze");
    applyButton_ = new QPushButton("Apply recommended channel");
    saveConfigButton_ = new QPushButton("Save config");
    buttonRow->addWidget(readRouterButton_);
    buttonRow->addWidget(scanButton_);
    buttonRow->addWidget(applyButton_);
    buttonRow->addStretch();
    buttonRow->addWidget(saveConfigButton_);
    routerForm->addRow(buttonRow);
    root->addWidget(routerBox);

    routerInfoLabel_ = new QLabel("Router status: not loaded");
    routerInfoLabel_->setWordWrap(true);
    recommendationLabel_ = new QLabel("Recommendation: none");
    recommendationLabel_->setWordWrap(true);
    root->addWidget(routerInfoLabel_);
    root->addWidget(recommendationLabel_);

    auto* splitter = new QSplitter(Qt::Horizontal);
    auto* leftTabs = new QTabWidget;
    networksTable_ = new QTableWidget;
    networksTable_->setColumnCount(7);
    networksTable_->setHorizontalHeaderLabels({"SSID", "BSSID", "Channel", "Band", "RSSI", "Width", "Security"});
    networksTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    networksTable_->setAlternatingRowColors(true);
    leftTabs->addTab(networksTable_, "Nearby networks");

    scoresTable_ = new QTableWidget;
    scoresTable_->setColumnCount(8);
    scoresTable_->setHorizontalHeaderLabels({"Primary", "Center", "DFS", "Score", "Overlap", "Load", "Risk", "Note"});
    scoresTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    scoresTable_->setAlternatingRowColors(true);
    leftTabs->addTab(scoresTable_, "Channel scores");

    auto* rightPanel = new QWidget;
    auto* rightLayout = new QVBoxLayout(rightPanel);
    occupancyChart_ = new OccupancyChart;
    scoreChart_ = new ScoreChart;
    logEdit_ = new QPlainTextEdit;
    logEdit_->setReadOnly(true);
    logEdit_->setMinimumHeight(220);
    rightLayout->addWidget(new QLabel("Channel occupancy"));
    rightLayout->addWidget(occupancyChart_);
    rightLayout->addWidget(new QLabel("Candidate scores"));
    rightLayout->addWidget(scoreChart_);
    rightLayout->addWidget(new QLabel("Run log"));
    rightLayout->addWidget(logEdit_);

    splitter->addWidget(leftTabs);
    splitter->addWidget(rightPanel);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    root->addWidget(splitter, 1);

    setCentralWidget(central);
    statusBar()->showMessage("Ready");

    connect(readRouterButton_, &QPushButton::clicked, this, [this] { runReadRouter(); });
    connect(scanButton_, &QPushButton::clicked, this, [this] { runScanAndAnalyze(); });
    connect(applyButton_, &QPushButton::clicked, this, [this] { runApplyRecommendation(); });
    connect(saveConfigButton_, &QPushButton::clicked, this, [this] { saveConfigFromUi(); });
}

void MainWindow::loadConfigToUi() {
    const QByteArray exePath = QApplication::applicationFilePath().toLocal8Bit();
    config_ = wifi::loadLocalConfig(exePath.constData());

    wifi::RouterConnectionOptions options;
    wifi::applyConfigToRouterOptions(config_, options);
    wifi::applyEnvironmentToRouterOptions(options);

    hostEdit_->setText(qs(options.host));
    userEdit_->setText(qs(options.user));
    passwordEdit_->setText(qs(options.password));
    hostKeyEdit_->setText(qs(options.hostKey));
    plinkEdit_->setText(qs(options.plinkPath));

    if (config_.loaded) {
        appendLog(QString("Loaded config: %1").arg(QString::fromStdString(config_.path.string())));
    } else {
        appendLog("No config.ini found. Fill the router fields and save config if needed.");
    }
}

void MainWindow::saveConfigFromUi() {
    runGuarded("Save config", [this] {
        const auto path = std::filesystem::current_path() / "config.ini";
        std::ofstream output(path);
        if (!output) {
            throw std::runtime_error("Cannot write config.ini.");
        }

        output << "[router]\n";
        output << "router_ip=" << ss(hostEdit_->text()) << "\n";
        output << "router_user=" << ss(userEdit_->text()) << "\n";
        output << "router_password=" << ss(passwordEdit_->text()) << "\n";
        output << "router_hostkey=" << ss(hostKeyEdit_->text()) << "\n";
        output << "plink_path=" << ss(plinkEdit_->text()) << "\n";
        output << "auto_apply=true\n";
        appendLog(QString("Saved config: %1").arg(QString::fromStdString(path.string())));
    });
}

wifi::RouterConnectionOptions MainWindow::routerOptionsFromUi() const {
    wifi::RouterConnectionOptions options;
    options.host = ss(hostEdit_->text());
    options.user = ss(userEdit_->text());
    options.password = ss(passwordEdit_->text());
    options.hostKey = ss(hostKeyEdit_->text());
    options.plinkPath = ss(plinkEdit_->text());
    return options;
}

wifi::AppRunOptions MainWindow::runOptionsFromUi(bool readRouter, bool applyRouter) const {
    wifi::AppRunOptions options;
    options.useSampleScan = sampleCheck_->isChecked();
    options.countryOverride = ss(countryEdit_->text());
    options.readRouter = readRouter;
    options.applyRouter = applyRouter;
    options.router = routerOptionsFromUi();
    return options;
}

void MainWindow::runReadRouter() {
    runGuarded("Read router", [this] {
        wifi::AppRunOptions options = runOptionsFromUi(true, false);
        options.useSampleScan = true;
        wifi::AppController controller;
        lastResult_ = controller.run(options);
        hasResult_ = true;
        renderRouterStatus(lastResult_.routerBefore);
        appendLog("Router information loaded.");
    });
}

void MainWindow::runScanAndAnalyze() {
    runGuarded("Scan and analyze", [this] {
        wifi::AppController controller;
        lastResult_ = controller.run(runOptionsFromUi(true, false));
        hasResult_ = true;
        renderResult(lastResult_);
        appendLog("Scan and analysis completed.");
    });
}

void MainWindow::runApplyRecommendation() {
    runGuarded("Apply channel", [this] {
        const auto answer = QMessageBox::question(
            this,
            "Confirm channel change",
            "The tool will rescan and set the router 5 GHz channel to the current recommendation. Continue?");
        if (answer != QMessageBox::Yes) {
            return;
        }

        wifi::AppController controller;
        lastResult_ = controller.run(runOptionsFromUi(true, true));
        hasResult_ = true;
        renderResult(lastResult_);
        appendLog(lastResult_.routerChanged
            ? "Router channel updated."
            : "Router already matches the recommendation; Wi-Fi reload was skipped.");
    });
}

void MainWindow::renderResult(const wifi::AppRunResult& result) {
    renderRouterStatus(result.routerAfter ? result.routerAfter : result.routerBefore);
    renderNetworks(result.displayScan);
    renderScores(result.analysis);
    occupancyChart_->setData(result.displayScan, result.analysis.scores);
    scoreChart_->setScores(result.analysis.scores);

    if (!result.analysis.scores.empty()) {
        const auto& rec = result.analysis.recommendation;
        recommendationLabel_->setText(QString("Recommendation: Primary %1 / Center %2 / %3 / Score %4 / Country %5")
            .arg(rec.block.primaryChannel)
            .arg(rec.block.centerChannel)
            .arg(rec.block.dfs ? "DFS" : "non-DFS")
            .arg(rec.score, 0, 'f', 1)
            .arg(qs(result.analysisScan.countryCode.empty() ? "UNKNOWN" : result.analysisScan.countryCode)));
    }

    if (result.hiddenManagedBssids > 0) {
        appendLog(QString("Excluded %1 managed router 5 GHz BSSID(s) from display and scoring.")
            .arg(result.hiddenManagedBssids));
    }
    for (const auto& warning : result.analysis.warnings) {
        appendLog(QString("Warning: %1").arg(qs(warning)));
    }
}

void MainWindow::renderRouterStatus(const std::optional<wifi::RouterStatus>& status) {
    if (!status) {
        routerInfoLabel_->setText("Router status: not loaded");
        return;
    }
    routerInfoLabel_->setText("Router status: " + routerSummary(*status));
}

void MainWindow::renderNetworks(const wifi::ScanResult& scan) {
    networksTable_->setRowCount(static_cast<int>(scan.networks.size()));
    for (int row = 0; row < static_cast<int>(scan.networks.size()); ++row) {
        const auto& network = scan.networks[row];
        setTableText(networksTable_, row, 0, qs(network.ssid.empty() ? "<hidden>" : network.ssid));
        setTableText(networksTable_, row, 1, qs(network.bssid.empty() ? "-" : network.bssid));
        setTableText(networksTable_, row, 2, QString::number(network.channel));
        setTableText(networksTable_, row, 3, bandLabel(network));
        setTableText(networksTable_, row, 4, QString("%1 dBm").arg(network.signalDbm));
        setTableText(networksTable_, row, 5, QString("%1M").arg(network.widthMHz));
        setTableText(networksTable_, row, 6, qs(network.security));
    }
}

void MainWindow::renderScores(const wifi::AnalysisResult& analysis) {
    scoresTable_->setRowCount(static_cast<int>(analysis.scores.size()));
    for (int row = 0; row < static_cast<int>(analysis.scores.size()); ++row) {
        const auto& score = analysis.scores[row];
        const double loadPenalty = score.interferencePenalty + score.densityPenalty + score.strongSignalPenalty;
        const double riskPenalty = score.dfsPenalty + score.regulatoryPenalty;
        setTableText(scoresTable_, row, 0, QString::number(score.block.primaryChannel));
        setTableText(scoresTable_, row, 1, QString::number(score.block.centerChannel));
        setTableText(scoresTable_, row, 2, score.block.dfs ? "yes" : "no");
        setTableText(scoresTable_, row, 3, QString::number(score.score, 'f', 1));
        setTableText(scoresTable_, row, 4, QString::number(score.overlappingNetworks));
        setTableText(scoresTable_, row, 5, QString::number(loadPenalty, 'f', 1));
        setTableText(scoresTable_, row, 6, QString::number(riskPenalty, 'f', 1));
        setTableText(scoresTable_, row, 7, qs(score.block.note));
    }
}

void MainWindow::appendLog(const QString& text) {
    logEdit_->appendPlainText(QString("[%1] %2")
        .arg(QDateTime::currentDateTime().toString("HH:mm:ss"))
        .arg(text));
}

void MainWindow::runGuarded(const QString& actionName, const std::function<void()>& action) {
    QApplication::setOverrideCursor(Qt::WaitCursor);
    statusBar()->showMessage(actionName + "...");
    readRouterButton_->setEnabled(false);
    scanButton_->setEnabled(false);
    applyButton_->setEnabled(false);
    saveConfigButton_->setEnabled(false);

    try {
        appendLog(actionName + " started.");
        action();
        statusBar()->showMessage(actionName + " completed", 5000);
    } catch (const std::exception& ex) {
        const QString message = QString::fromUtf8(ex.what());
        appendLog(actionName + " failed: " + message);
        QMessageBox::critical(this, actionName + " failed", message);
        statusBar()->showMessage(actionName + " failed", 5000);
    }

    readRouterButton_->setEnabled(true);
    scanButton_->setEnabled(true);
    applyButton_->setEnabled(true);
    saveConfigButton_->setEnabled(true);
    QApplication::restoreOverrideCursor();
}
