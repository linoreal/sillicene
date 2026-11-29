#ifndef UPDATE_RELEASE_H
#define UPDATE_RELEASE_H

#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QUrl>

namespace UpdateRelease {

// GitHub repository that hosts the update releases. Fork and official builds embed the
// repository they were built from; source builds fall back to the upstream project. The
// SILLICENE_UPDATE_REPOSITORY environment variable overrides it at runtime, which lets a
// single installation track another repository without a rebuild.
[[nodiscard]] QString Repository();

[[nodiscard]] QUrl LatestUrl();
[[nodiscard]] QUrl TagUrl(const QString& tag);
[[nodiscard]] QUrl PageUrl(const QString& tag);
[[nodiscard]] QUrl DownloadUrl(const QString& tag, const QString& asset);

struct Info {
	QString    tag;
	QUrl       page_url;
	QUrl       download_url;
	QByteArray sha256;
	qint64     size = 0;
	QDateTime  published_at;
	QString    error;
};

enum class VersionRelation { Current, Newer, Older, Unknown };

[[nodiscard]] QString         PlatformSuffix();
[[nodiscard]] Info            Parse(const QByteArray& data, const QString& platform_suffix);
[[nodiscard]] VersionRelation Compare(const Info& latest, const Info& current);

} // namespace UpdateRelease

#endif // UPDATE_RELEASE_H
