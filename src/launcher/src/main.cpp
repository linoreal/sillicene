#include "mainDialog.h"
#include "launcherTheme.h"

#include <QApplication>
#include <QIcon>

int main(int argc, char* argv[]) {
	QApplication a(argc, argv);
	// The .ico carries every title-bar, taskbar and Explorer size.
	QApplication::setWindowIcon(QIcon(QStringLiteral(":/icons/sillicene.ico")));
	LauncherTheme::Initialize(a);

	MainDialog w;

	w.emit Start();

	w.show();

	return QApplication::exec();
}
