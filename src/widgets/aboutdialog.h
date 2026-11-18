#ifndef ABOUTDIALOG_H
#define ABOUTDIALOG_H

#include "widgets/dialogframe.h"

class AboutDialog : public DialogFrame
{
    Q_OBJECT

public:
    explicit AboutDialog(QWidget *parent = nullptr);
    ~AboutDialog() override;
};

#endif // ABOUTDIALOG_H
