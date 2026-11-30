#ifndef SNOW_SHOT_TEXTTRANSLATIONPROTOCOL_H
#define SNOW_SHOT_TEXTTRANSLATIONPROTOCOL_H

#include "snow_shot/network/snowshotapiclient.h"
#include "snow_shot/translation/translationlanguagecatalog.h"
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QUrlQuery>
#include <optional>

namespace snow_shot::text_translation {
inline const QString googleWebRpcId = QStringLiteral("MkEWBc");
inline constexpr qsizetype googleWebTextLimit = 5'000;

inline bool googleWebVerificationRequired(const QUrl& redirect) {
    const auto host = redirect.host();
    return (host == u"www.google.com" || host == u"translate.google.com" ||
            host == u"www.google.com.hk" || host == u"translate.google.com.hk") &&
           redirect.path() == u"/sorry/index";
}

inline std::optional<QString> language(const QString& provider, const QString& code, bool target) {
    const bool googleWeb = provider == googleWebTranslationProvider;
    const bool google = googleWeb || provider == googleTranslationProvider;
    const bool libre = provider == libreTranslationProvider;
    if (google || provider == microsoftTranslationProvider || libre) {
        if (!target && (code.isEmpty() || code == u"auto"))
            return googleWeb || libre ? QStringLiteral("auto") : QString();
        if (google) {
            if (code == u"zh-Hans")
                return QStringLiteral("zh-CN");
            if (code == u"zh-Hant")
                return QStringLiteral("zh-TW");
        } else if (provider == libreTranslationProvider) {
            if (code == u"zh-Hans")
                return QStringLiteral("zh");
            if (code == u"zh-Hant")
                return QStringLiteral("zt");
        }
        for (const auto& language : translation::translationLanguages()) {
            if (code == QLatin1StringView(language.code))
                return code;
        }
        return std::nullopt;
    }

    const QStringList codes{
        QStringLiteral("auto"),   QStringLiteral("ar"), QStringLiteral("de"),
        QStringLiteral("en"),     QStringLiteral("es"), QStringLiteral("fr"),
        QStringLiteral("hi"),     QStringLiteral("it"), QStringLiteral("ja"),
        QStringLiteral("pt"),     QStringLiteral("ru"), QStringLiteral("th"),
        QStringLiteral("tr"),     QStringLiteral("vi"), QStringLiteral("zh-Hans"),
        QStringLiteral("zh-Hant")};
    const auto index = codes.indexOf(code);
    if (index < 0 || (target && index == 0))
        return std::nullopt;
    if (provider == QStringLiteral("deepl") || provider == QStringLiteral("deeplx")) {
        if (index == 0)
            return provider == QStringLiteral("deeplx") ? QStringLiteral("AUTO") : QString();
        if (code.startsWith(QStringLiteral("zh-")))
            return target ? (code == QStringLiteral("zh-Hant") ? QStringLiteral("ZH-HANT")
                                                               : QStringLiteral("ZH-HANS"))
                          : QStringLiteral("ZH");
        return code.toUpper();
    }
    if (provider == QStringLiteral("baidu")) {
        const QStringList mapped{
            QStringLiteral("auto"), QStringLiteral("ara"), QStringLiteral("de"),
            QStringLiteral("en"),   QStringLiteral("spa"), QStringLiteral("fra"),
            QStringLiteral("hi"),   QStringLiteral("it"),  QStringLiteral("jp"),
            QStringLiteral("pt"),   QStringLiteral("ru"),  QStringLiteral("th"),
            QStringLiteral("tr"),   QStringLiteral("vie"), QStringLiteral("zh"),
            QStringLiteral("cht")};
        return mapped[index];
    }
    if (code == QStringLiteral("zh-Hans"))
        return QStringLiteral("zh-CHS");
    if (code == QStringLiteral("zh-Hant"))
        return QStringLiteral("zh-CHT");
    return code;
}
inline QUrl endpoint(const TextTranslationConfiguration& config,
                     const SnowShotTranslationRequest& request) {
    QUrl url(config.endpoint);
    if (config.provider == googleWebTranslationProvider) {
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("rpcids"), googleWebRpcId);
        query.addQueryItem(QStringLiteral("source-path"), QStringLiteral("/"));
        query.addQueryItem(QStringLiteral("rt"), QStringLiteral("c"));
        url.setQuery(query);
    } else if (config.provider == microsoftTranslationProvider) {
        const auto source = language(config.provider, request.sourceLanguage, false);
        const auto target = language(config.provider, request.targetLanguage, true);
        if (!source || !target)
            return {};
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("api-version"), QStringLiteral("3.0"));
        query.addQueryItem(QStringLiteral("to"), *target);
        if (!source->isEmpty())
            query.addQueryItem(QStringLiteral("from"), *source);
        url.setQuery(query);
    }
    return url;
}

inline QByteArray digest(const QString& value, QCryptographicHash::Algorithm algorithm) {
    return QCryptographicHash::hash(value.toUtf8(), algorithm).toHex();
}
inline QByteArray body(const TextTranslationConfiguration& config,
                       const SnowShotTranslationRequest& request, const QString& salt,
                       const QString& timestamp) {
    const auto source = language(config.provider, request.sourceLanguage, false);
    const auto target = language(config.provider, request.targetLanguage, true);
    if (!source || !target)
        return {};
    if (config.provider == googleWebTranslationProvider) {
        const QJsonArray input{request.text, *source, *target, true};
        const QJsonArray arguments{input, QJsonArray{QJsonValue(QJsonValue::Null)}};
        const QJsonArray call{
            googleWebRpcId,
            QString::fromUtf8(QJsonDocument(arguments).toJson(QJsonDocument::Compact)),
            QJsonValue(QJsonValue::Null), QStringLiteral("generic")};
        const QJsonArray batch{QJsonValue(call)};
        const auto payload =
            QJsonDocument(QJsonArray{QJsonValue(batch)}).toJson(QJsonDocument::Compact);
        return "f.req=" + QUrl::toPercentEncoding(QString::fromUtf8(payload));
    }
    if (config.provider == googleTranslationProvider) {
        QJsonObject object{{QStringLiteral("q"), request.text},
                           {QStringLiteral("target"), *target},
                           {QStringLiteral("format"), QStringLiteral("text")}};
        if (!source->isEmpty())
            object.insert(QStringLiteral("source"), *source);
        return QJsonDocument(object).toJson(QJsonDocument::Compact);
    }
    if (config.provider == microsoftTranslationProvider) {
        return QJsonDocument(QJsonArray{QJsonObject{{QStringLiteral("Text"), request.text}}})
            .toJson(QJsonDocument::Compact);
    }
    if (config.provider == libreTranslationProvider) {
        QJsonObject object{{QStringLiteral("q"), request.text},
                           {QStringLiteral("source"), *source},
                           {QStringLiteral("target"), *target},
                           {QStringLiteral("format"), QStringLiteral("text")}};
        if (!config.apiKey.isEmpty())
            object.insert(QStringLiteral("api_key"), config.apiKey);
        return QJsonDocument(object).toJson(QJsonDocument::Compact);
    }
    if (config.provider == QStringLiteral("deeplx")) {
        return QJsonDocument(QJsonObject{{QStringLiteral("text"), request.text},
                                         {QStringLiteral("source_lang"), *source},
                                         {QStringLiteral("target_lang"), *target}})
            .toJson(QJsonDocument::Compact);
    }
    if (config.provider == QStringLiteral("deepl")) {
        QJsonObject object{{QStringLiteral("text"), QJsonArray{request.text}},
                           {QStringLiteral("target_lang"), *target}};
        if (!source->isEmpty())
            object.insert(QStringLiteral("source_lang"), *source);
        return QJsonDocument(object).toJson(QJsonDocument::Compact);
    }
    QList<QPair<QString, QString>> fields{{QStringLiteral("q"), request.text},
                                          {QStringLiteral("from"), *source},
                                          {QStringLiteral("to"), *target},
                                          {QStringLiteral("salt"), salt}};
    if (config.provider == QStringLiteral("baidu")) {
        fields.append({QStringLiteral("appid"), config.applicationId});
        fields.append(
            {QStringLiteral("sign"),
             QString::fromLatin1(digest(config.applicationId + request.text + salt + config.apiKey,
                                        QCryptographicHash::Md5))});
    } else {
        // Count Unicode code points, not UTF-8 bytes or UTF-16 surrogate halves.
        const auto points = request.text.toStdU32String();
        const QString input = points.size() <= 20
                                  ? request.text
                                  : QString::fromUcs4(points.data(), 10) +
                                        QString::number(static_cast<qulonglong>(points.size())) +
                                        QString::fromUcs4(points.data() + points.size() - 10, 10);
        fields.append({QStringLiteral("appKey"), config.applicationId});
        fields.append({QStringLiteral("signType"), QStringLiteral("v3")});
        fields.append({QStringLiteral("curtime"), timestamp});
        fields.append({QStringLiteral("strict"), QStringLiteral("true")});
        fields.append({QStringLiteral("sign"),
                       QString::fromLatin1(
                           digest(config.applicationId + input + salt + timestamp + config.apiKey,
                                  QCryptographicHash::Sha256))});
    }
    QByteArray encoded;
    for (const auto& field : fields) {
        if (!encoded.isEmpty())
            encoded += '&';
        encoded +=
            QUrl::toPercentEncoding(field.first) + '=' + QUrl::toPercentEncoding(field.second);
    }
    return encoded;
}
struct Response {
    QString text;
    QString code;
    bool valid = false;
    bool throttled = false;
};
inline Response parseGoogleWeb(const QByteArray& bytes) {
    // This response starts with an XSSI prefix, followed by JSON frames separated by newlines.
    if (!bytes.startsWith(")]}'"))
        return {};
    for (const auto& line : bytes.split('\n')) {
        const auto frame = line.trimmed();
        if (!frame.startsWith('['))
            continue;
        for (const auto& value : QJsonDocument::fromJson(frame).array()) {
            const auto reply = value.toArray();
            if (reply.at(0).toString() != u"wrb.fr" || reply.at(1).toString() != googleWebRpcId)
                continue;

            const auto data = QJsonDocument::fromJson(reply.at(2).toString().toUtf8()).array();
            const auto translation = data.at(1).toArray().at(0).toArray().at(0).toArray();
            QString text;
            for (const auto& segment : translation.at(5).toArray()) {
                const auto segmentText = segment.toArray().at(0);
                if (!segmentText.isString())
                    return {};
                const auto part = segmentText.toString();
                if (!text.isEmpty() && !part.isEmpty() && !text.back().isSpace() &&
                    !part.front().isSpace())
                    text += u' ';
                text += part;
            }
            if (text.isEmpty())
                text = translation.at(0).toString();
            return {text, {}, !text.trimmed().isEmpty()};
        }
    }
    return {};
}

inline Response parse(const QString& provider, const QByteArray& bytes) {
    if (provider == googleWebTranslationProvider)
        return parseGoogleWeb(bytes);
    Response result;
    const auto document = QJsonDocument::fromJson(bytes);
    if (provider == microsoftTranslationProvider && document.isArray()) {
        const auto inputs = document.array();
        if (inputs.size() != 1)
            return result;
        const auto entries =
            inputs.first().toObject().value(QStringLiteral("translations")).toArray();
        if (entries.size() == 1) {
            result.text = entries.first().toObject().value(QStringLiteral("text")).toString();
            result.valid = !result.text.trimmed().isEmpty();
        }
        return result;
    }
    if (!document.isObject())
        return result;
    const auto object = document.object();
    if (provider == googleTranslationProvider || provider == microsoftTranslationProvider) {
        const auto error = object.value(QStringLiteral("error")).toObject();
        if (!error.isEmpty()) {
            const int code = error.value(QStringLiteral("code")).toInt(-1);
            result.code = QString::number(code);
            result.throttled = code == 429 || (code >= 429000 && code < 430000);
            return result;
        }
        if (provider == microsoftTranslationProvider)
            return result;
        const auto entries =
            object.value(QStringLiteral("data")).toObject()
                .value(QStringLiteral("translations")).toArray();
        if (entries.size() == 1) {
            result.text =
                entries.first().toObject().value(QStringLiteral("translatedText")).toString();
            result.valid = !result.text.trimmed().isEmpty();
        }
        return result;
    }
    if (provider == libreTranslationProvider) {
        result.text = object.value(QStringLiteral("translatedText")).toString();
        result.valid = !object.contains(QStringLiteral("error")) && !result.text.trimmed().isEmpty();
        return result;
    }
    if (provider == QStringLiteral("deeplx")) {
        const auto code = object.value(QStringLiteral("code"));
        if (!code.isDouble() || code.toDouble() != code.toInt(-1))
            return result;
        if (code.toInt() != 200) {
            result.code = QString::number(code.toInt());
            result.throttled = code.toInt() == 429;
            return result;
        }
        const auto data = object.value(QStringLiteral("data"));
        if (data.isString()) {
            result.text = data.toString();
            result.valid = !result.text.trimmed().isEmpty();
        }
        return result;
    }
    const auto error =
        object.value(provider == QStringLiteral("youdao") ? QStringLiteral("errorCode")
                                                          : QStringLiteral("error_code"));
    if (!error.isUndefined()) {
        result.code = error.isString() ? error.toString() : QString::number(error.toInt(-1));
        if (result.code != QStringLiteral("0") &&
            !(provider == QStringLiteral("baidu") && result.code == QStringLiteral("52000"))) {
            result.throttled =
                (provider == QStringLiteral("baidu") && result.code == QStringLiteral("54003")) ||
                (provider == QStringLiteral("youdao") &&
                 (result.code == QStringLiteral("411") || result.code == QStringLiteral("412")));
            return result;
        }
        result.code.clear();
    }
    const auto entries =
        object.value(provider == QStringLiteral("deepl")   ? QStringLiteral("translations")
                     : provider == QStringLiteral("baidu") ? QStringLiteral("trans_result")
                                                           : QStringLiteral("translation"));
    if (!entries.isArray() || entries.toArray().isEmpty())
        return result;
    QStringList texts;
    for (const auto& entry : entries.toArray()) {
        const auto text = provider == QStringLiteral("youdao")
                              ? entry
                              : entry.toObject().value(provider == QStringLiteral("deepl")
                                                           ? QStringLiteral("text")
                                                           : QStringLiteral("dst"));
        if (!text.isString())
            return result;
        texts.append(text.toString());
    }
    result.text = texts.join(u'\n');
    result.valid = !result.text.trimmed().isEmpty();
    return result;
}
} // namespace snow_shot::text_translation
#endif
