#include "snow_shot/network/snowshotapiclient.h"
#include "snow_shot/presentation/settings/settingsregistry.h"
#include "snow_shot/presentation/settings/settingssearchindex.h"

#include <QApplication>
#include <cstdlib>
#include <iostream>

namespace settings = snow_shot::presentation::settings;

namespace {
void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}
} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    const auto& registry = settings::builtInSettingsRegistry();
    require(registry.isValid() && !registry.fieldForText(settings::SettingsTextBinding::ServerUrl),
            "vendor server settings are absent from a valid registry");
    const settings::SettingsSearchIndex search(registry);
    for (const auto& entry : search.search(QStringLiteral("Server address"))) {
        require(entry.location.itemId != u"api.server-url", "vendor server is absent from search");
    }
    const QString vendorUrl = QStringLiteral("https://example.test");
    SnowShotApiClient client(vendorUrl, nullptr, SnowShotApiClient::ServicePolicy::CustomOnly);
    require(client.baseUrl().isEmpty() && !client.setBaseUrl(vendorUrl),
            "a stale vendor preference cannot reenable network requests");
    return 0;
}
