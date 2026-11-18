#include "widgets/aboutdialog.h"
#include "widgets/button.h"

#include <QCoreApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPixmap>
#include <QVBoxLayout>
#include <QWidget>

AboutDialog::AboutDialog(QWidget *parent) : DialogFrame(tr("Acerca de V-ACTA"), parent)
{
    setObjectName(QStringLiteral("AboutDialog"));
    resize(520, 430);

    QVBoxLayout *layout = contentLayout();
    layout->setContentsMargins(24, 18, 24, 16);
    layout->setSpacing(8);

    auto *icon = new QLabel(this);
    icon->setAlignment(Qt::AlignCenter);
    const QPixmap pixmap(QStringLiteral(":/icons/v-acta.ico"));
    if (!pixmap.isNull())
        icon->setPixmap(pixmap.scaled(96, 96, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    layout->addWidget(icon, 0, Qt::AlignHCenter);

    auto *name = new QLabel(QStringLiteral("V-ACTA"), this);
    name->setObjectName(QStringLiteral("AboutName"));
    name->setAlignment(Qt::AlignCenter);
    layout->addWidget(name);

    auto *accent = new QWidget(this);
    accent->setFixedSize(84, 3);
    accent->setAttribute(Qt::WA_StyledBackground, true);
    accent->setStyleSheet(QStringLiteral("background-color: #3ad5ff; border: none;"));
    layout->addWidget(accent, 0, Qt::AlignHCenter);

    auto *version = new QLabel(tr("Versión %1").arg(QCoreApplication::applicationVersion()), this);
    version->setObjectName(QStringLiteral("AboutVersion"));
    version->setAlignment(Qt::AlignCenter);
    layout->addWidget(version);

    layout->addSpacing(8);

    auto *description = new QLabel(tr("Captura, composición y grabación audiovisual"), this);
    description->setObjectName(QStringLiteral("AboutDescription"));
    description->setAlignment(Qt::AlignCenter);
    description->setWordWrap(true);
    layout->addWidget(description);

    layout->addSpacing(8);

    auto *author = new QLabel(QStringLiteral("Victor Algaba"), this);
    author->setObjectName(QStringLiteral("AboutAuthor"));
    author->setAlignment(Qt::AlignCenter);
    layout->addWidget(author);

    auto *basedOn = new QLabel(tr("Interfaz basada en RADIT"), this);
    basedOn->setObjectName(QStringLiteral("AboutMuted"));
    basedOn->setAlignment(Qt::AlignCenter);
    layout->addWidget(basedOn);

    auto *license = new QLabel(tr("GPLv3 · FFmpeg (GPLv3)"), this);
    license->setObjectName(QStringLiteral("AboutMuted"));
    license->setAlignment(Qt::AlignCenter);
    layout->addWidget(license);

    layout->addStretch(1);

    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    auto *close = new Button(this);
    close->setText(tr("Cerrar"));
    close->setFixedSize(86, 26);
    buttons->addWidget(close);
    layout->addLayout(buttons);

    connect(close, &Button::clicked, this, &QWidget::close);
}

AboutDialog::~AboutDialog() = default;
