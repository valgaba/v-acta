#include "mainwindow.h"

#include "capture/videoconfigurationservice.h"
#include "capture/videodevicemanager.h"
#include "capture/videodevicepropertiesservice.h"
#include "capture/videodevicesettingsstore.h"
#include "composition/compositionview.h"
#include "composition/overlayitem.h"
#include "composition/textoverlayitem.h"
#include "core/SettingsManager.h"
#include "recording/recordingcontroller.h"
#include "recording/recordingrecovery.h"
#include "recording/storageestimator.h"
#include "widgets/aboutdialog.h"
#include "widgets/devicespanel.h"
#include "widgets/layerspanel.h"
#include "widgets/optionsdialog.h"
#include "widgets/panel.h"
#include "widgets/previewpanel.h"
#include "widgets/propertiespanel.h"
#include "widgets/recordingpanel.h"
#include "widgets/videodevicepropertiesdialog.h"

#include <QAction>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QImage>
#include <QInputDialog>
#include <QKeySequence>
#include <QLabel>
#include <QMediaDevices>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QProgressDialog>
#include <QSettings>
#include <QSize>
#include <QSplitter>
#include <QStatusBar>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("V-ACTA"));
    setMinimumSize(900, 600);
    resize(1280, 800);

    buildWorkspace();
    buildMenuBar();
    buildStatusBar();
    applySettings();
    restoreInterface();

    // Se deja arrancar la ventana antes de buscar grabaciones sin finalizar.
    QTimer::singleShot(1500, this, &MainWindow::checkInterruptedRecordings);
}

MainWindow::~MainWindow() = default;

// -----------------------------------------------------------------------------
// Area de trabajo
// -----------------------------------------------------------------------------

void MainWindow::buildWorkspace()
{
    auto *central = new QWidget(this);
    central->setObjectName(QStringLiteral("centralwidget"));

    auto *centralLayout = new QVBoxLayout(central);
    centralLayout->setContentsMargins(0, 0, 0, 0);
    centralLayout->setSpacing(0);
    setCentralWidget(central);

    m_mainSplitter = new QSplitter(Qt::Vertical, central);
    m_mainSplitter->setHandleWidth(1);

    m_topSplitter = new QSplitter(Qt::Horizontal);
    m_topSplitter->setHandleWidth(1);

    m_rightSplitter = new QSplitter(Qt::Vertical);
    m_rightSplitter->setHandleWidth(1);

    m_devicesPanel = new DevicesPanel;
    m_devicesPanel->setObjectName(QStringLiteral("DevicesPanel"));
    m_devicesPanel->setMinimumWidth(240);
    m_devicesPanel->setMinimumHeight(200);

    m_previewPanel = new PreviewPanel;
    m_previewPanel->setObjectName(QStringLiteral("PreviewPanel"));
    m_previewPanel->setMinimumHeight(240);

    m_propertiesPanel = new PropertiesPanel;
    m_propertiesPanel->setObjectName(QStringLiteral("PropertiesPanel"));
    m_propertiesPanel->setMinimumHeight(260);
    m_rightSplitter->addWidget(m_propertiesPanel);

    m_layersPanel = new LayersPanel;
    m_layersPanel->setObjectName(QStringLiteral("LayersPanel"));
    m_layersPanel->setMinimumHeight(220);
    m_rightSplitter->addWidget(m_layersPanel);

    m_topSplitter->addWidget(m_devicesPanel);
    m_topSplitter->addWidget(m_previewPanel);
    m_topSplitter->addWidget(m_rightSplitter);

    m_recordingPanel = new RecordingPanel;
    m_recordingPanel->setObjectName(QStringLiteral("RecordingPanel"));

    m_recording = new RecordingController(m_previewPanel->composition(), this);

    m_mediaDevices = new QMediaDevices(this);
    connect(m_mediaDevices, &QMediaDevices::audioInputsChanged, this, [this]() {
        if (m_devicesPanel)
            m_devicesPanel->refreshAudioDevices();
    });

    m_storageTimer = new QTimer(this);
    m_storageTimer->setInterval(5000);
    connect(m_storageTimer, &QTimer::timeout,
            this, &MainWindow::updateStorageInfo);
    m_storageTimer->start();

    m_cpuTimer = new QTimer(this);
    m_cpuTimer->setInterval(1000);
    connect(m_cpuTimer, &QTimer::timeout, this, [this]() {
        if (!m_recordingPanel)
            return;
        const double usage = m_cpuMonitor.sample();
        m_recordingPanel->setCpuUsage(usage);
    });
    m_cpuTimer->start();
    m_cpuMonitor.sample();
    if (m_recordingPanel)
        m_recordingPanel->setCpuUsage(-1.0);

    // El volumen se guarda al dejar de mover el control, no en cada paso.
    m_volumeSaveTimer = new QTimer(this);
    m_volumeSaveTimer->setSingleShot(true);
    m_volumeSaveTimer->setInterval(400);
    connect(m_volumeSaveTimer, &QTimer::timeout, this, []() {
        SettingsManager::instance().save();
    });

    connect(m_recording, &RecordingController::storageBytesChanged, this,
            [this](qint64 bytes, qint64 elapsedMs) {
                m_storageMeasuredBytes = bytes;
                m_storageMeasuredMs = elapsedMs;
            });

    connect(m_recordingPanel, &RecordingPanel::recordRequested, this, [this]() {
        if (!m_recording->isRecording()) {
            m_statusState->setText(tr("Iniciando grabación…"));
            m_recording->start();
        }
    });
    connect(m_recordingPanel, &RecordingPanel::pauseRequested,
            m_recording, &RecordingController::togglePause);
    connect(m_recordingPanel, &RecordingPanel::stopRequested, this, [this]() {
        if (m_recording->isRecording()) {
            m_statusState->setText(tr("Finalizando grabación…"));
            m_recording->stop();
        }
    });
    connect(m_recordingPanel, &RecordingPanel::audioVolumeChanged, this,
            [this](int volume) {
                AppConfig &config = SettingsManager::instance().config();
                if (config.audio.volume == volume)
                    return;
                config.audio.volume = volume;
                if (m_recording)
                    m_recording->setAudioVolume(volume);
                if (m_volumeSaveTimer)
                    m_volumeSaveTimer->start();
            });

    connect(m_recording, &RecordingController::started, this, [this]() {
        m_recordingPanel->setRecording(true);
        m_recordingPanel->setElapsed(0);
        m_storageMeasuredBytes = 0;
        m_storageMeasuredMs = 0;
        m_statusState->setText(tr("Grabando"));
        updateRecordingActions();
        updateStorageInfo();
    });
    connect(m_recording, &RecordingController::paused, this, [this]() {
        m_recordingPanel->setPaused(true);
        m_statusState->setText(tr("En pausa"));
        updateRecordingActions();
    });
    connect(m_recording, &RecordingController::resumed, this, [this]() {
        m_recordingPanel->setPaused(false);
        m_statusState->setText(tr("Grabando"));
        updateRecordingActions();
    });
    connect(m_recording, &RecordingController::stopped, this, [this](const QString &path) {
        m_recordingPanel->setRecording(false);
        m_recordingPanel->setElapsed(0);
        m_storageMeasuredBytes = 0;
        m_storageMeasuredMs = 0;
        m_statusState->setText(tr("Grabación finalizada"));
        updateRecordingActions();
        updateStorageInfo();
        if (!m_closing)
            m_recording->refreshAudioMonitor();
        if (!m_closing) {
            QString info;
            const QString notice = m_recording->lastFinishNotice();
            if (!notice.isEmpty())
                info = notice + QStringLiteral("\n\n");

            info += tr("Archivo guardado:\n%1")
                        .arg(QDir::toNativeSeparators(path));
            const QString logPath = m_recording->lastLogPath();
            if (!logPath.isEmpty()) {
                info += tr("\n\nRegistro de diagnóstico:\n%1")
                            .arg(QDir::toNativeSeparators(logPath));
            }
            info += tr("\n\nComprueba la reproducción completa antes de dar la "
                       "grabación por válida.");

            if (m_recording->lastFinishComplete()) {
                QMessageBox::information(this, tr("Grabación finalizada"), info);
            } else {
                m_statusState->setText(tr("Grabación incompleta"));
                QMessageBox::warning(this, tr("Grabación incompleta"), info);
            }
        }
    });
    connect(m_recording, &RecordingController::errorOccurred, this, [this](const QString &message) {
        m_recordingPanel->setRecording(false);
        m_recordingPanel->setElapsed(0);
        m_storageMeasuredBytes = 0;
        m_storageMeasuredMs = 0;
        m_statusState->setText(tr("Error de grabación"));
        updateRecordingActions();
        updateStorageInfo();
        if (!m_closing)
            m_recording->refreshAudioMonitor();
        if (!m_closing)
            QMessageBox::warning(this, tr("Grabación"), message);
    });
    connect(m_recording, &RecordingController::warningOccurred, this,
            [this](const QString &message) {
                m_statusState->setText(tr("Aviso de grabación"));
                m_statusState->setToolTip(message);
                m_recordingPanel->setStateText(tr("Aviso"));
                statusBar()->showMessage(message, 15000);
            });
    connect(m_recording, &RecordingController::processingChanged, this,
            [this](bool busy, const QString &message) {
                if (!busy) {
                    if (m_finishDialog) {
                        m_finishDialog->hide();
                        m_finishDialog->deleteLater();
                        m_finishDialog = nullptr;
                    }
                    return;
                }

                if (!m_finishDialog) {
                    m_finishDialog = new QProgressDialog(this);
                    m_finishDialog->setWindowTitle(tr("V-ACTA"));
                    m_finishDialog->setWindowFlag(Qt::WindowCloseButtonHint, false);
                    m_finishDialog->setWindowModality(Qt::ApplicationModal);
                    m_finishDialog->setCancelButton(nullptr);
                    m_finishDialog->setRange(0, 0);
                    m_finishDialog->setMinimumDuration(0);
                    m_finishDialog->setAutoClose(false);
                    m_finishDialog->setAutoReset(false);
                    m_finishDialog->setMinimumWidth(360);
                }

                m_finishDialog->setLabelText(
                    message.isEmpty() ? tr("Finalizando la grabación…") : message);
                m_finishDialog->show();
                m_finishDialog->raise();
            });
    connect(m_recording, &RecordingController::elapsedChanged,
            m_recordingPanel, &RecordingPanel::setElapsed);
    connect(m_recording, &RecordingController::audioLevelsChanged,
            m_recordingPanel, &RecordingPanel::setLevels);
    connect(m_recording, &RecordingController::frameDropped, this, [this](qint64 total) {
        m_statusState->setToolTip(tr("Fotogramas perdidos: %1").arg(total));
    });

    m_mainSplitter->addWidget(m_topSplitter);
    m_mainSplitter->addWidget(m_recordingPanel);

    centralLayout->addWidget(m_mainSplitter);

    m_topSplitter->setStretchFactor(1, 1);
    m_mainSplitter->setStretchFactor(0, 1);

    m_rightSplitter->setSizes({360, 300});
    m_topSplitter->setSizes({280, 720, 340});
    m_mainSplitter->setSizes({640, 72});

    m_propertiesPanel->setCompositionView(m_previewPanel->composition());
    m_layersPanel->setCompositionView(m_previewPanel->composition());

    connect(m_devicesPanel, &DevicesPanel::deviceSelected,
            this, &MainWindow::onDeviceSelected);
    connect(m_devicesPanel, &DevicesPanel::audioDeviceSelected,
            this, &MainWindow::handleAudioDeviceSelected);
    connect(m_devicesPanel, &DevicesPanel::propertiesRequested,
            this, &MainWindow::openDeviceProperties);
    connect(m_previewPanel->composition(), &CompositionView::textEditRequested,
            this, &MainWindow::editTextLayer);
    connect(m_previewPanel->composition(), &CompositionView::contextMenuRequested,
            this, &MainWindow::showCompositionMenu);
    connect(m_devicesPanel, &DevicesPanel::cameraToggleRequested,
            this, [this]() {
                setCameraMuted(!m_cameraMuted);
            });

    m_capture = new VideoDeviceManager(this);

    connect(m_capture, &VideoDeviceManager::frameReady, this, [this](const QImage &image) {
        if (m_cameraMuted)
            return;
        m_captureRetries = 0;
        m_previewPanel->composition()->setVideoImage(image);
    });
    connect(m_capture, &VideoDeviceManager::captureStarted, this, [this]() {
        updateRecordingBackendInfo();
        if (m_cameraMuted)
            return;
        if (!isRecordingNow()) {
            m_statusState->setText(tr("Capturando"));
            m_recordingPanel->setStateText(tr("Cámara activa"));
        }
    });
    connect(m_capture, &VideoDeviceManager::captureStopped, this, [this]() {
        if (m_stoppingCapture)
            return;

        if (!isRecordingNow()) {
            m_statusState->setText(m_cameraMuted ? tr("Cámara desactivada") : tr("Sin señal"));
            m_recordingPanel->setStateText(m_cameraMuted ? tr("Cámara desactivada")
                                                         : tr("Sin captura"));
        }
        m_previewPanel->composition()->clearVideo();
        if (!m_cameraMuted)
            m_previewPanel->composition()->setPlaceholder(tr("Sin señal de vídeo"));

        // La captura se ha detenido sin que la aplicación lo pidiera: no se
        // puede seguir grabando con un fotograma congelado.
        if (isRecordingNow() && m_recording) {
            m_recording->stopWithReason(
                tr("La captura de vídeo se ha detenido inesperadamente. La "
                   "grabación se cierra para no guardar un acta sin imagen."));
        }
    });
    connect(m_capture, &VideoDeviceManager::errorOccurred,
            this, &MainWindow::handleCaptureError);
    connect(m_capture, &VideoDeviceManager::formatChanged, this, [this](const QSize &, qreal) {
        if (!m_capture)
            return;

        const VideoFormatInfo input = m_capture->currentFormat();
        if (m_recording)
            m_recording->setInputFormat(input);

        if (isRecordingNow())
            return;

        const VideoOutputPlan plan = VideoConfigurationService::plan(
            input, SettingsManager::instance().config().recording,
            m_previewPanel->composition()->canvasSize());
        m_recordingPanel->setResolution(
            QStringLiteral("%1 x %2").arg(plan.resolution.width()).arg(plan.resolution.height()));
        m_recordingPanel->setFps(plan.fps);
        m_recordingPanel->setQuality(
            SettingsManager::instance().config().recording.quality);
        m_statusFps->setText(tr("FPS: %1").arg(plan.fps));
        updateStorageInfo();
    });
}

// -----------------------------------------------------------------------------
// Menus
// -----------------------------------------------------------------------------

void MainWindow::buildMenuBar()
{
    auto *menubar = new QMenuBar(this);
    menubar->setObjectName(QStringLiteral("menubar"));
    setMenuBar(menubar);

    // Archivo -----------------------------------------------------------------
    QMenu *fileMenu = menubar->addMenu(tr("&Archivo"));

    QAction *quitAction = fileMenu->addAction(tr("Salir"));
    quitAction->setShortcut(QKeySequence(QStringLiteral("Ctrl+Q")));
    quitAction->setMenuRole(QAction::QuitRole);
    connect(quitAction, &QAction::triggered, this, &QWidget::close);

    // Ver ---------------------------------------------------------------------
    QMenu *viewMenu = menubar->addMenu(tr("&Ver"));

    const auto addPanelAction = [this, viewMenu](const QString &text, Panel *panel) {
        QAction *action = viewMenu->addAction(text);
        action->setCheckable(true);
        action->setChecked(true);
        action->setProperty("panelName", panel->objectName());
        connect(action, &QAction::toggled, panel, &QWidget::setVisible);
        connect(panel, &Panel::closeRequested, action, [action]() {
            action->setChecked(false);
        });
        m_panelActions.append(action);
    };

    addPanelAction(tr("Mostrar dispositivos"), m_devicesPanel);
    addPanelAction(tr("Mostrar previsualización"), m_previewPanel);
    addPanelAction(tr("Mostrar propiedades"), m_propertiesPanel);
    addPanelAction(tr("Mostrar capas"), m_layersPanel);
    addPanelAction(tr("Mostrar grabación"), m_recordingPanel);

    viewMenu->addSeparator();
    QAction *resetAction = viewMenu->addAction(tr("Restablecer interfaz"));
    connect(resetAction, &QAction::triggered, this, &MainWindow::resetInterface);

    // Dispositivos ------------------------------------------------------------
    QMenu *devicesMenu = menubar->addMenu(tr("&Dispositivos"));

    QAction *refreshDevices = devicesMenu->addAction(tr("Actualizar lista"));
    connect(refreshDevices, &QAction::triggered, this, [this]() {
        m_devicesPanel->refresh();
    });

    QAction *selectDevice = devicesMenu->addAction(tr("Seleccionar cámara..."));
    connect(selectDevice, &QAction::triggered, this, [this]() {
        showPanel(m_devicesPanel);
        m_devicesPanel->focusList();
    });

    // Grabacion ---------------------------------------------------------------
    QMenu *recordingMenu = menubar->addMenu(tr("&Grabación"));

    m_startRecordingAction = recordingMenu->addAction(tr("Iniciar grabación"));
    m_startRecordingAction->setShortcut(QKeySequence(QStringLiteral("F9")));
    connect(m_startRecordingAction, &QAction::triggered, this, [this]() {
        if (!m_recording->isRecording()) {
            m_statusState->setText(tr("Iniciando grabación…"));
            m_recording->start();
        }
    });

    m_pauseRecordingAction = recordingMenu->addAction(tr("Pausar"));
    m_pauseRecordingAction->setShortcut(QKeySequence(QStringLiteral("F10")));
    connect(m_pauseRecordingAction, &QAction::triggered,
            m_recording, &RecordingController::togglePause);

    m_stopRecordingAction = recordingMenu->addAction(tr("Detener"));
    m_stopRecordingAction->setShortcut(QKeySequence(QStringLiteral("F11")));
    connect(m_stopRecordingAction, &QAction::triggered, this, [this]() {
        if (m_recording->isRecording()) {
            m_statusState->setText(tr("Finalizando grabación…"));
            m_recording->stop();
        }
    });

    // Composicion -------------------------------------------------------------
    QMenu *compositionMenu = menubar->addMenu(tr("&Composición"));

    QAction *addText = compositionMenu->addAction(tr("Añadir texto"));
    connect(addText, &QAction::triggered, this, &MainWindow::addTextLayer);

    QAction *addImage = compositionMenu->addAction(tr("Añadir imagen"));
    connect(addImage, &QAction::triggered, this, &MainWindow::addImageLayer);

    QAction *addClock = compositionMenu->addAction(tr("Añadir reloj"));
    connect(addClock, &QAction::triggered, this, &MainWindow::addClockLayer);

    compositionMenu->addSeparator();
    QAction *duplicateLayer = compositionMenu->addAction(tr("Duplicar capa"));
    connect(duplicateLayer, &QAction::triggered, this, [this]() {
        m_previewPanel->composition()->duplicateSelected();
    });

    QAction *removeLayer = compositionMenu->addAction(tr("Eliminar capa"));
    connect(removeLayer, &QAction::triggered, this, [this]() {
        m_previewPanel->composition()->removeSelected();
    });

    QAction *centerLayer = compositionMenu->addAction(tr("Centrar capa en el lienzo"));
    connect(centerLayer, &QAction::triggered, this, [this]() {
        m_previewPanel->composition()->centerItem(
            m_previewPanel->composition()->selectedItem());
    });

    // Opciones ----------------------------------------------------------------
    QMenu *optionsMenu = menubar->addMenu(tr("&Opciones"));
    QAction *optionsAction = optionsMenu->addAction(tr("Opciones..."));
    connect(optionsAction, &QAction::triggered, this, &MainWindow::openOptions);

    // Ayuda -------------------------------------------------------------------
    QMenu *helpMenu = menubar->addMenu(tr("A&yuda"));
    QAction *aboutAction = helpMenu->addAction(tr("Acerca de V-ACTA"));
    connect(aboutAction, &QAction::triggered, this, [this]() {
        AboutDialog dialog(this);
        dialog.exec();
    });

    updateRecordingActions();
}

void MainWindow::showPanel(Panel *panel)
{
    if (!panel)
        return;

    for (QAction *action : m_panelActions) {
        if (action->property("panelName").toString() == panel->objectName()) {
            action->setChecked(true);
            break;
        }
    }

    panel->show();
}

// -----------------------------------------------------------------------------
// Composicion
// -----------------------------------------------------------------------------

void MainWindow::addTextLayer()
{
    bool accepted = false;
    const QString text = QInputDialog::getMultiLineText(
        this, tr("Añadir texto"), tr("Contenido del texto:"),
        tr("Texto"), &accepted);

    if (!accepted)
        return;

    m_previewPanel->composition()->addText(text.trimmed().isEmpty() ? tr("Texto") : text);
    m_previewPanel->composition()->setFocus();
}

void MainWindow::addImageLayer()
{
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Añadir imagen"), QString(),
        tr("Imágenes (*.png *.jpg *.jpeg *.svg);;Todos los archivos (*.*)"));

    if (path.isEmpty())
        return;

    QString error;
    if (!m_previewPanel->composition()->addImage(path, &error))
        QMessageBox::warning(this, tr("Añadir imagen"), error);

    m_previewPanel->composition()->setFocus();
}

void MainWindow::addClockLayer()
{
    m_previewPanel->composition()->addClock();
    m_previewPanel->composition()->setFocus();
}

void MainWindow::editTextLayer(TextOverlayItem *item)
{
    if (!item)
        return;

    bool accepted = false;
    const QString text = QInputDialog::getMultiLineText(
        this, tr("Editar texto"), tr("Contenido del texto:"), item->text(), &accepted);

    if (!accepted)
        return;

    item->setText(text);
    m_previewPanel->composition()->updateItem(item);
    m_previewPanel->composition()->notifyItemChanged(item);
}

// -----------------------------------------------------------------------------
// Configuracion y estado
// -----------------------------------------------------------------------------

void MainWindow::applySettings()
{
    const AppConfig &config = SettingsManager::instance().config();
    const bool capturing = m_capture && m_capture->isActive() && !m_cameraMuted;
    const bool recordingNow = isRecordingNow();
    const bool recordingAvailable = RecordingController::isAvailable();

    VideoFormatInfo input;
    if (m_capture)
        input = m_capture->currentFormat();
    if (!input.isValid()) {
        input = VideoConfigurationService::savedInputFormat(
            config.video.deviceId);
    }

    if (m_recording && input.isValid())
        m_recording->setInputFormat(input);

    const VideoOutputPlan plan = VideoConfigurationService::plan(
        input, config.recording,
        m_previewPanel->composition()->canvasSize());
    if (!recordingNow) {
        m_statusFps->setText(tr("FPS: %1").arg(plan.fps));
        m_recordingPanel->setFps(plan.fps);
        m_recordingPanel->setResolution(
            QStringLiteral("%1 x %2")
                .arg(plan.resolution.width())
                .arg(plan.resolution.height()));
        m_recordingPanel->setQuality(config.recording.quality);
    }

    m_recordingPanel->setCaptureAvailable(recordingAvailable);
    m_recordingPanel->setAudioVolume(config.audio.volume);

    if (m_devicesPanel)
        m_devicesPanel->refreshAudioDevices();

    if (m_recording)
        m_recording->refreshAudioMonitor();

    const QString deviceName = m_devicesPanel->selectedDeviceName();
    m_recordingPanel->setDeviceName(deviceName);
    m_statusDevice->setText(deviceName.isEmpty()
                                ? tr("Dispositivo: —")
                                : tr("Dispositivo: %1").arg(deviceName));
    if (!capturing && !recordingNow) {
        if (!recordingAvailable)
            m_statusState->setText(tr("FFmpeg no encontrado"));
        else
            m_statusState->setText(m_cameraMuted
                                       ? tr("Cámara desactivada")
                                       : deviceName.isEmpty() ? tr("Sin dispositivo")
                                                              : tr("Listo"));
    }

    if (!m_cameraMuted && !deviceName.isEmpty())
        QTimer::singleShot(0, this, &MainWindow::startCapture);

    if (m_previewPanel)
        m_previewPanel->composition()->refreshClocks();

    updateStorageInfo();
    updateRecordingActions();
}

void MainWindow::onDeviceSelected(const QString &id, const QString &name)
{
    Q_UNUSED(id)

    m_captureRetries = 0;
    m_recordingPanel->setDeviceName(name);
    m_statusDevice->setText(tr("Dispositivo: %1").arg(name));

    if (isRecordingNow()) {
        m_statusState->setText(tr("Detén la grabación para cambiar de dispositivo"));
        return;
    }

    if (m_cameraMuted) {
        if (!isRecordingNow())
            m_statusState->setText(tr("Cámara desactivada"));
        return;
    }

    if (m_capture->isActive() && m_devicesPanel->selectedDeviceId() == m_activeDeviceId) {
        if (!isRecordingNow())
            m_statusState->setText(tr("Capturando"));
        return;
    }

    if (!isRecordingNow())
        m_statusState->setText(tr("Iniciando cámara…"));
    startCapture();
}

void MainWindow::handleAudioDeviceSelected(const QString &id, const QString &name)
{
    AppConfig &config = SettingsManager::instance().config();

    if (isRecordingNow()) {
        m_statusState->setText(tr("Detén la grabación para cambiar de audio"));
        // Se devuelve el desplegable a la entrada configurada, fuera del propio
        // manejador de la seleccion.
        const QString currentId = config.audio.inputId;
        QTimer::singleShot(0, this, [this, currentId]() {
            if (m_devicesPanel)
                m_devicesPanel->selectAudioDevice(currentId);
        });
        return;
    }

    config.audio.inputId = id;
    config.audio.inputName = name;
    SettingsManager::instance().save();

    if (id.isEmpty()) {
        if (m_recording)
            m_recording->stopAudioMonitor();
        if (!m_capture || !m_capture->isActive())
            m_statusState->setText(tr("Audio desactivado"));
        statusBar()->showMessage(tr("Grabación sin audio"), 5000);
        return;
    }

    QString error;
    if (m_recording && !m_recording->refreshAudioMonitor(&error)) {
        m_statusState->setText(tr("No se pudo activar la entrada de audio"));
        QMessageBox::warning(this, tr("Audio"), error);
        return;
    }

    if (!m_capture || !m_capture->isActive())
        m_statusState->setText(tr("Audio: %1").arg(name));
    statusBar()->showMessage(tr("Entrada de audio: %1").arg(name), 5000);
}

void MainWindow::openDeviceProperties(const QString &devicePath, const QString &name)
{
    Q_UNUSED(name)

    if (devicePath.isEmpty())
        return;

    const VideoDeviceInfo device =
        VideoDevicePropertiesService::device(devicePath);
    if (!device.isValid()) {
        QMessageBox::warning(this, tr("Propiedades del dispositivo"),
                             tr("El dispositivo ya no está disponible."));
        return;
    }

    QList<VideoFormatInfo> formats;
    if (m_capture)
        formats = m_capture->formatsForDevice(devicePath);
    if (formats.isEmpty())
        formats = VideoDevicePropertiesService::formats(devicePath);

    VideoFormatInfo current;
    if (m_capture && m_capture->activeDeviceId() == devicePath)
        current = m_capture->currentFormat();
    if (!current.isValid()) {
        current = VideoDevicePropertiesService::formatFromConfig(
            devicePath, VideoDeviceSettingsStore::instance().formatFor(devicePath));
    }
    if (!current.isValid())
        current = VideoDevicePropertiesService::defaultFormat(devicePath);

    if (current.isValid()) {
        bool found = false;
        for (const VideoFormatInfo &format : formats) {
            if (format.key() == current.key()) {
                found = true;
                break;
            }
        }
        if (!found)
            formats.append(current);
    }

    if (formats.isEmpty()) {
        QMessageBox::warning(
            this, tr("Propiedades del dispositivo"),
            tr("La cámara no ha devuelto formatos utilizables. "
               "No se muestran opciones inventadas."));
        return;
    }

    auto applyHandler = [this](const QString &devicePath,
                               const VideoFormatInfo &format,
                               QString *error) {
        if (isRecordingNow()) {
            if (error)
                *error = tr("Detén la grabación antes de cambiar el formato.");
            return false;
        }
        if (m_cameraMuted) {
            if (error)
                *error = tr("Activa la cámara antes de aplicar el formato.");
            return false;
        }
        if (!m_capture) {
            if (error)
                *error = tr("No hay un gestor de captura disponible.");
            return false;
        }

        if (!m_capture->applyFormat(devicePath, format, error))
            return false;

        m_activeDeviceId = m_capture->activeDeviceId();
        m_devicesPanel->selectDevice(devicePath);

        if (m_recording)
            m_recording->setInputFormat(m_capture->currentFormat());

        const VideoOutputPlan plan = VideoConfigurationService::plan(
            m_capture->currentFormat(),
            SettingsManager::instance().config().recording,
            m_previewPanel->composition()->canvasSize());
        m_recordingPanel->setResolution(
            QStringLiteral("%1 x %2")
                .arg(plan.resolution.width())
                .arg(plan.resolution.height()));
        m_recordingPanel->setFps(plan.fps);
        m_recordingPanel->setQuality(
            SettingsManager::instance().config().recording.quality);
        m_statusFps->setText(tr("FPS: %1").arg(plan.fps));

        updateRecordingBackendInfo();
        updateStorageInfo();

        const VideoDeviceInfo info =
            VideoDevicePropertiesService::device(devicePath);
        m_recordingPanel->setDeviceName(info.name);
        m_statusDevice->setText(tr("Dispositivo: %1").arg(info.name));
        m_statusState->setText(tr("Formato de captura aplicado"));
        return true;
    };

    VideoDevicePropertiesDialog dialog(
        device, formats, current, isRecordingNow(),
        applyHandler,
        [this](const QString &path) {
            return m_capture ? m_capture->formatsForDevice(path)
                             : VideoDevicePropertiesService::formats(path);
        },
        [this](const QString &path) {
            return m_capture ? m_capture->controlsForDevice(path)
                             : QList<VideoControlInfo>();
        },
        [this](const QString &path, const QString &controlId, int value,
               bool automatic, QString *error) {
            if (!m_capture) {
                if (error)
                    *error = tr("No hay un gestor de captura disponible.");
                return false;
            }
            return m_capture->applyControl(path, controlId, value, automatic,
                                           error);
        },
        m_previewPanel->composition()->canvasSize(),
        this);

    // La vista previa reutiliza los fotogramas de la captura activa.
    // No se abre una segunda instancia de la camara.
    if (m_capture) {
        connect(m_capture, &VideoDeviceManager::frameReady,
                &dialog, &VideoDevicePropertiesDialog::setPreviewFrame);
    }

    dialog.exec();
}

void MainWindow::startCapture()
{
    if (!m_capture || m_cameraMuted)
        return;

    if (isRecordingNow())
        return;

    const QString deviceId = m_devicesPanel->selectedDeviceId();
    if (deviceId.isEmpty()) {
        stopCapture();
        return;
    }

    if (deviceId == m_activeDeviceId && m_capture->isActive())
        return;

    m_activeDeviceId = deviceId;

    QString error;
    if (!m_capture->start(deviceId, &error)) {
        m_activeDeviceId.clear();
        handleCaptureError(error);
        return;
    }

    if (m_recording)
        m_recording->setInputFormat(m_capture->currentFormat());

    if (m_recording)
        updateRecordingBackendInfo();

    if (!isRecordingNow()) {
        m_statusState->setText(tr("Iniciando cámara…"));
        m_recordingPanel->setStateText(tr("Iniciando…"));
    }
}

void MainWindow::stopCapture()
{
    if (m_capture) {
        m_stoppingCapture = true;
        m_capture->stop();
        m_stoppingCapture = false;
    }

    m_activeDeviceId.clear();

    if (m_previewPanel) {
        m_previewPanel->composition()->clearVideo();
        m_previewPanel->composition()->setPlaceholder(
            m_cameraMuted ? tr("Cámara desactivada") : tr("Sin señal de vídeo"));
    }
    if (!isRecordingNow()) {
        if (m_recordingPanel) {
            m_recordingPanel->setStateText(m_cameraMuted ? tr("Cámara desactivada")
                                                         : tr("Sin captura"));
        }
        if (m_statusState) {
            m_statusState->setText(m_cameraMuted ? tr("Cámara desactivada")
                                                 : tr("Sin dispositivo"));
        }
    }
}

void MainWindow::updateRecordingBackendInfo()
{
    if (!m_recording || !m_capture)
        return;

    QString backend = m_capture->backendName();
    const QString details = m_capture->backendDetails();
    if (!details.isEmpty())
        backend += QStringLiteral(" — ") + details;

    m_recording->setCaptureBackendName(backend);
}

void MainWindow::updateStorageInfo()
{
    if (!m_recordingPanel)
        return;

    const AppConfig &config = SettingsManager::instance().config();

    VideoFormatInfo input;
    if (m_capture)
        input = m_capture->currentFormat();
    if (!input.isValid())
        input = VideoConfigurationService::savedInputFormat(
            config.video.deviceId);

    const qint64 measuredBytes = isRecordingNow() ? m_storageMeasuredBytes : 0;
    const qint64 measuredMs = isRecordingNow() ? m_storageMeasuredMs : 0;

    const StorageInfo info = StorageEstimator::estimate(
        config.recording.directory, config.recording, input,
        m_previewPanel->composition()->canvasSize(),
        measuredBytes, measuredMs);

    if (m_recordingPanel)
        m_recordingPanel->setStorageInfo(info);
}

void MainWindow::checkInterruptedRecordings()
{
    if (isRecordingNow())
        return;

    const AppConfig config = SettingsManager::instance().config();

    const QList<InterruptedRecording> items =
        RecordingRecovery::scan(config.recording.directory);
    if (items.isEmpty())
        return;

    if (QMessageBox::question(
            this, tr("Grabaciones sin finalizar"),
            tr("Se han encontrado %1 grabación(es) que no se cerraron "
               "correctamente.\n\n¿Quieres recuperarlas ahora? Se unirán el "
               "vídeo y el audio sin volver a codificar la imagen.")
                .arg(items.size()),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes)
        != QMessageBox::Yes) {
        return;
    }

    QStringList recovered;
    QStringList failed;

    QProgressDialog progress(tr("Recuperando grabaciones…"), QString(), 0,
                             static_cast<int>(items.size()), this);
    progress.setWindowTitle(tr("Recuperación"));
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setMinimumDuration(0);
    progress.setAutoClose(false);
    progress.setAutoReset(false);

    for (int index = 0; index < items.size(); ++index) {
        const InterruptedRecording &item = items.at(index);

        progress.setLabelText(tr("Recuperando %1…").arg(item.baseName));
        progress.setValue(index);
        QCoreApplication::processEvents();

        QString outputPath;
        QString error;
        bool ok = RecordingRecovery::recover(
            item, RecordingController::ffmpegPath(),
            config.recording.format, &outputPath, &error);

        if (!ok && config.recording.format != QLatin1String("mkv")) {
            ok = RecordingRecovery::recover(
                item, RecordingController::ffmpegPath(),
                QStringLiteral("mkv"), &outputPath, &error);
        }

        if (ok) {
            recovered << QDir::toNativeSeparators(outputPath);
            QFile::remove(item.videoPath);
            if (!item.audioPath.isEmpty())
                QFile::remove(item.audioPath);
        } else {
            failed << tr("%1: %2").arg(item.baseName, error);
        }
    }

    progress.setValue(static_cast<int>(items.size()));
    progress.close();

    QString summary;
    if (!recovered.isEmpty())
        summary = tr("Grabaciones recuperadas:\n%1").arg(recovered.join(QLatin1Char('\n')));

    if (!failed.isEmpty()) {
        if (!summary.isEmpty())
            summary += QStringLiteral("\n\n");
        summary += tr("No se pudieron recuperar:\n%1").arg(failed.join(QLatin1Char('\n')));
    }

    if (failed.isEmpty()) {
        QMessageBox::information(this, tr("Recuperación completada"), summary);
    } else {
        QMessageBox::warning(this, tr("Recuperación de grabaciones"), summary);
    }
}

void MainWindow::handleCaptureError(const QString &message)
{
    if (!m_capture || m_cameraMuted)
        return;

    m_stoppingCapture = true;
    m_capture->stop();
    m_stoppingCapture = false;
    m_activeDeviceId.clear();

    if (isRecordingNow()) {
        // Grabar sin imagen no es aceptable: se cierra el acta y se avisa.
        m_captureRetries = 0;
        m_previewPanel->composition()->clearVideo();
        m_previewPanel->composition()->setPlaceholder(tr("Sin señal de vídeo"));
        m_statusState->setText(tr("Error de cámara"));
        m_recordingPanel->setStateText(tr("Aviso: cámara"));

        if (m_recording) {
            m_recording->stopWithReason(
                tr("La cámara ha dejado de entregar imagen (%1). La grabación se "
                   "detiene para no guardar un acta sin vídeo.").arg(message));
        }
        return;
    }

    if (m_captureRetries < 2) {
        ++m_captureRetries;
        m_statusState->setText(tr("Reconectando cámara…"));
        m_recordingPanel->setStateText(tr("Reconectando…"));
        QTimer::singleShot(1500, this, &MainWindow::startCapture);
        return;
    }

    m_captureRetries = 0;
    m_statusState->setText(tr("Error de captura"));
    m_recordingPanel->setStateText(tr("Sin captura"));

    m_previewPanel->composition()->clearVideo();
    m_previewPanel->composition()->setPlaceholder(tr("Sin señal de vídeo"));

    QMessageBox::warning(this, tr("Captura de vídeo"), message);
}

void MainWindow::setCameraMuted(bool muted)
{
    if (m_cameraMuted == muted)
        return;

    m_cameraMuted = muted;

    if (m_devicesPanel)
        m_devicesPanel->setCameraEnabled(!muted);

    if (muted) {
        if (m_previewPanel)
            m_previewPanel->composition()->setVideoEnabled(false);
        stopCapture();
        if (m_previewPanel) {
            m_previewPanel->composition()->clearVideo();
            m_previewPanel->composition()->setPlaceholder(tr("Cámara desactivada"));
        }
        if (m_statusState && !isRecordingNow())
            m_statusState->setText(tr("Cámara desactivada"));
        if (m_recordingPanel && !isRecordingNow())
            m_recordingPanel->setStateText(tr("Cámara desactivada"));
    } else {
        if (m_previewPanel) {
            m_previewPanel->composition()->setVideoEnabled(true);
            m_previewPanel->composition()->setPlaceholder(tr("Sin señal de vídeo"));
        }
        if (m_statusState && !isRecordingNow())
            m_statusState->setText(tr("Listo"));
        startCapture();
    }
}

void MainWindow::showCompositionMenu(const QPoint &globalPosition)
{
    QMenu menu(this);

    QAction *addText = menu.addAction(tr("Añadir texto"));
    connect(addText, &QAction::triggered, this, &MainWindow::addTextLayer);

    QAction *addImage = menu.addAction(tr("Añadir imagen"));
    connect(addImage, &QAction::triggered, this, &MainWindow::addImageLayer);

    QAction *addClock = menu.addAction(tr("Añadir reloj"));
    connect(addClock, &QAction::triggered, this, &MainWindow::addClockLayer);

    menu.addSeparator();

    OverlayItem *selected = m_previewPanel->composition()->selectedItem();

    QAction *center = menu.addAction(tr("Centrar en el lienzo"));
    center->setEnabled(selected != nullptr);
    connect(center, &QAction::triggered, this, [this, selected]() {
        m_previewPanel->composition()->centerItem(selected);
    });

    QAction *duplicate = menu.addAction(tr("Duplicar capa"));
    duplicate->setEnabled(selected != nullptr);
    connect(duplicate, &QAction::triggered, this, [this]() {
        m_previewPanel->composition()->duplicateSelected();
    });

    QAction *remove = menu.addAction(tr("Eliminar capa"));
    remove->setEnabled(selected != nullptr && !selected->isLocked());
    connect(remove, &QAction::triggered, this, [this]() {
        m_previewPanel->composition()->removeSelected();
    });

    menu.exec(globalPosition);
}

bool MainWindow::isRecordingNow() const
{
    return m_recording && m_recording->isRecording();
}

void MainWindow::updateRecordingActions()
{
    if (!m_startRecordingAction || !m_pauseRecordingAction || !m_stopRecordingAction)
        return;

    const bool available = RecordingController::isAvailable();
    const bool recording = isRecordingNow();
    const bool paused = recording && m_recording->isPaused();

    m_startRecordingAction->setEnabled(available && !recording);
    m_pauseRecordingAction->setEnabled(recording);
    m_pauseRecordingAction->setText(paused ? tr("Reanudar") : tr("Pausar"));
    m_stopRecordingAction->setEnabled(recording);
}

void MainWindow::openOptions()
{
    VideoFormatInfo input;
    if (m_capture)
        input = m_capture->currentFormat();
    OptionsDialog dialog(this, input,
                         m_previewPanel->composition()->canvasSize());
    if (dialog.exec() == QDialog::Accepted) {
        applySettings();
        if (!m_capture->isActive() && !isRecordingNow())
            m_statusState->setText(tr("Opciones guardadas"));
    }
}

// -----------------------------------------------------------------------------
// Barra de estado
// -----------------------------------------------------------------------------

void MainWindow::buildStatusBar()
{
    QStatusBar *bar = statusBar();
    bar->setObjectName(QStringLiteral("statusbar"));

    m_statusState = new QLabel(tr("Listo"));
    m_statusFps = new QLabel(tr("FPS: —"));
    m_statusDevice = new QLabel(tr("Dispositivo: —"));

    bar->addWidget(m_statusState);
    bar->addPermanentWidget(m_statusFps);
}

// -----------------------------------------------------------------------------
// Interfaz persistente (interface.ini)
// -----------------------------------------------------------------------------

void MainWindow::resetInterface()
{
    for (QAction *action : m_panelActions) {
        if (action)
            action->setChecked(true);
    }

    m_rightSplitter->setSizes({360, 300});
    m_topSplitter->setSizes({280, 720, 340});
    m_mainSplitter->setSizes({640, 72});
}

void MainWindow::saveInterface() const
{
    const QString file = QDir(QCoreApplication::applicationDirPath())
                             .filePath(QStringLiteral("interface.ini"));
    QSettings settings(file, QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("Interface"));
    settings.setValue(QStringLiteral("geometry"), saveGeometry());
    settings.setValue(QStringLiteral("mainSplitter"), m_mainSplitter->saveState());
    settings.setValue(QStringLiteral("topSplitter"), m_topSplitter->saveState());
    settings.setValue(QStringLiteral("rightSplitter"), m_rightSplitter->saveState());

    const QList<Panel *> panels = {
        m_devicesPanel, m_previewPanel, m_propertiesPanel, m_layersPanel, m_recordingPanel
    };
    for (Panel *panel : panels)
        settings.setValue(QStringLiteral("visible/") + panel->objectName(), !panel->isHidden());

    settings.endGroup();
    settings.sync();
}

void MainWindow::restoreInterface()
{
    const QString file = QDir(QCoreApplication::applicationDirPath())
                             .filePath(QStringLiteral("interface.ini"));
    QSettings settings(file, QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("Interface"));

    if (settings.contains(QStringLiteral("geometry")))
        restoreGeometry(settings.value(QStringLiteral("geometry")).toByteArray());
    if (settings.contains(QStringLiteral("mainSplitter")))
        m_mainSplitter->restoreState(settings.value(QStringLiteral("mainSplitter")).toByteArray());
    if (settings.contains(QStringLiteral("topSplitter")))
        m_topSplitter->restoreState(settings.value(QStringLiteral("topSplitter")).toByteArray());
    if (settings.contains(QStringLiteral("rightSplitter")))
        m_rightSplitter->restoreState(settings.value(QStringLiteral("rightSplitter")).toByteArray());

    for (QAction *action : m_panelActions) {
        const QString key = QStringLiteral("visible/") + action->property("panelName").toString();
        if (settings.contains(key))
            action->setChecked(settings.value(key).toBool());
    }

    settings.endGroup();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    // Mientras se cierra el archivo no se permite salir: destruir los objetos
    // en mitad de la mezcla dejaria la grabacion sin finalizar.
    if (m_finishDialog) {
        event->ignore();
        return;
    }

    if (isRecordingNow()) {
        const QMessageBox::StandardButton answer = QMessageBox::question(
            this, tr("Grabación en curso"),
            tr("Se está grabando. ¿Detener la grabación y salir?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);

        if (answer != QMessageBox::Yes) {
            event->ignore();
            return;
        }

        m_closing = true;
        m_statusState->setText(tr("Finalizando grabación…"));
        m_recording->stop();
    }

    if (m_capture)
        m_capture->stop();

    if (m_recording)
        m_recording->stopAudioMonitor();

    if (m_volumeSaveTimer && m_volumeSaveTimer->isActive()) {
        m_volumeSaveTimer->stop();
        SettingsManager::instance().save();
    }

    saveInterface();
    QMainWindow::closeEvent(event);
}

