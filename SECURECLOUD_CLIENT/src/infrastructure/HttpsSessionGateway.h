#pragma once

#include <QElapsedTimer>
#include <QList>
#include <QNetworkAccessManager>
#include <QSslCertificate>
#include <QSslConfiguration>
#include <QString>
#include <QTimer>

#include "application/gateway/ISessionGateway.h"
#include "infrastructure/GatewayConfig.h"

class QNetworkReply;

/// @file HttpsSessionGateway.h

namespace infrastructure {

/// @brief The REAL adapter of the port ISessionGateway: logs in through HTTPS (POST /auth/login).
/// @details ASYNCHRONOUS and single-threaded: login() sends the request and returns at once;
///          the answer arrives later through the Qt event loop and is delivered by loginFinished().
///          Exactly ONE loginFinished() per login() call.
///          Security : TLS 1.2 or later, the server certificate AND its host name are verified, 
///          the dev CA is ADDED to the system CAs, ignoreSslErrors() is never called,
///          redirections are never followed, no Authorization header.
///          The decision is taken from the HTTP STATUS (not from QNetworkReply::error()): no status at all
///          means SERVER_UNREACHABLE.
///          Logs: request id, status, error name, duration. NEVER the body, the password or a token.
///
class HttpsSessionGateway final : public application::ISessionGateway {
    Q_OBJECT

public:
    /// @param config the settings (validated here; an invalid config makes every login() fail).
    ///        The dev CA file is read once, here.
	///
    explicit HttpsSessionGateway(GatewayConfig config, QObject* parent = nullptr);

    /// @brief Aborts a running request, silently (no signal is emitted).
	///
    ~HttpsSessionGateway() override;

    /// @brief Sends the login request and returns immediately. The result comes through loginFinished().
    /// @details An invalid config, or a request already running, gives SERVER_UNREACHABLE (emitted at once).
	/// @details Config, build the Request, post HTTP and connect signal to wait the reply :
	///		     - QNetworkAccessManager -> post(httpRequest, AuthJsonMapper::buildLoginBody(loginRequest));
	///          - connect QNetworkReply::finished() --with--> HttpsSessionGateway::onReplyFinished();
	///
    void login(const application::LoginRequestDTO& loginRequest) override;

private slots:
    void onReplyFinished();   ///< QNetworkAccessManager network answered (or failed, or was aborted)
    void onDeadline();        ///< login total time is over: abort the request

private:
    /// Logs (id, status, result, duration) and emits loginFinished(). The ONLY place that emits.
    void finish(const application::AuthResult& result, int httpStatus);

    GatewayConfig            m_config;			///< Configuration See main() : QProcessEnvironment::systemEnvironment()
    QString                  m_configError;     ///< empty "" if the config is valid
    QSslConfiguration        m_sslConfig;       ///< TLS settings, built once
	
    QNetworkAccessManager    m_manager;         ///< NatworkManager MEMBER: it lives as long as the gateway (owned)
    QNetworkReply*           m_reply = nullptr; ///< the running request (not owned by us: the manager owns it)	
	
    QTimer                   m_deadline;        ///< timeout: connected with HttpsSessionGateway::onDeadline() in the constructor	
    bool                     m_timedOut = false;
    QElapsedTimer            m_elapsed;			///< display: "duration_ms=" in the qInfo() of the ::finish() report (may be logged in a next version)
	
    QString                  m_requestId;

};

} // namespace infrastructure

/* Developper guide :
===================================================================

*** Qt-Documentation :

 * - Qt Network API :
		"The Qt Network module provides a set of APIs for programming applications that use TCP/IP.
		Operations such as requests, cookies, and sending data over HTTP are handled by various C++ classes.
		- Building with CMake : Use the find_package() command to locate the needed module component in the Qt6 package:
			| find_package(Qt6 REQUIRED COMPONENTS Network)
			| target_link_libraries(mytarget PRIVATE Qt6::Network)
		"
 * - QNetworkAccessManager Class
		"The Network Access API is constructed around ONE QNetworkAccessManager object, which holds the common configuration and settings for the requests it sends.
		It contains the proxy and cache configuration, as well as the signals related to such issues, and reply signals that can be used to monitor the progress of a network operation. One QNetworkAccessManager instance should be enough for the whole Qt application.
		Since QNetworkAccessManager is based on QObject, it can only be used from the thread it belongs to."

 * - QElapsedTimer Class:
		"QElapsedTimer class is usually used to quickly calculate how much time has elapsed between two events.
		Its API is similar to that of QTime, so code that was using that can be ported quickly to the new class.
		The typical use-case for the class is to determine how much time was spent in a slow operation".
		qint64 QElapsedTimer::elapsed() const { Returns the number of milliseconds since this QElapsedTimer was last started.}
		
		
*/