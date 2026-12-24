#pragma once
class MainWindow;
class QWidget;
// Pages are created on demand and destroyed when the user leaves them.
QWidget* makePage(int index, MainWindow& window);
