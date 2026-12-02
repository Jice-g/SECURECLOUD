#include "infrastructure/HttpsSessionGateway.h"

#include <utility>

#include <QByteArray>
#include <QCoreApplication>
#include <QDebug>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSslSocket>
#include <QUuid>

#include "domain/model/TimeStamp.h"
#include "infrastructure/AuthJsonMapper.h"

namespace infrastructure {

using application::AuthError;
using application::AuthResult;

namespace {

/// @brief Helper : implementsterms of the Gateway contract
///                 "Retry-After: ONLY the form "number of seconds" is read (not the HTTP date). Anything else gives 0 ("unknown"). "
///  @note the mapper can't distinguish "server said 0" from "unknown" 
///  @note Qt doc :
///        * QString::toInt(bool& ok) never throws : reports failure via 'ok', no exception.
///        * Latin-1 is used for the byte-to-string conversion: safe for ASCII digits,
///          it prevents a mis-encoded UTF-8 sequence from being read as a valid integer by accident.
///		   * QString::toInt(): "Returns the string converted to an int using base 10(...) Leading and trailing whitespace is ignored"
///
int parseRetryAfter(const QByteArray& header)
{
    bool ok = false;	
    const int seconds = QString::fromLatin1(header).toInt(&ok);  
	
    return (ok && (seconds > 0) ) ? seconds : 0;
}

} // namespace

HttpsSessionGateway::HttpsSessionGateway(GatewayConfig config, QObject* parent)
    : application::ISessionGateway(parent), m_config(std::move(config))
{
    m_configError = m_config.validate();

    // TLS settings, built once. Start from the defaults (they hold the SYSTEM certificate authorities).
    m_sslConfig = QSslConfiguration::defaultConfiguration();
    m_sslConfig.setProtocol(QSsl::TlsV1_2OrLater);
    m_sslConfig.setPeerVerifyMode(QSslSocket::VerifyPeer);
    if (m_configError.isEmpty()) {
        m_sslConfig.addCaCertificates(m_config.loadCaCertificates());   // ADDED, the system CAs stay
    }
    // The host name check is left to its default (on): we never touch it.

    m_deadline.setSingleShot(true);
    connect(&m_deadline, &QTimer::timeout, this, &HttpsSessionGateway::onDeadline);
}

HttpsSessionGateway::~HttpsSessionGateway()
{
    if (m_reply != nullptr) {
		
        m_reply->disconnect(this);   // so that abort() does NOT call onReplyFinished() (silent)
        m_reply->abort();
        m_reply->deleteLater(); // programmed for the next turn of the loop (see QT doc : QNetworkReply QNetworkAccessManager :
								// "Do not directly delete it inside the slot connected to finished()"
								
        m_reply = nullptr;  // safer if there's any chance of (later) a subclass access (put it here now and don't think of it after)
    }
}

void HttpsSessionGateway::login(const application::LoginRequestDTO& loginRequest)
{
	// HTTP header needs a Request UUID
    m_requestId = QUuid::createUuid().toString(QUuid::WithoutBraces); // Request Id in the HTTP header

    m_elapsed.start();

    // Defence in depth (main.cpp validates first): bad config or a request already running.
    if (!m_configError.isEmpty() || m_reply != nullptr) {
        finish(AuthResult::failure(AuthError::SERVER_UNREACHABLE), 0);
        return;
    }

	// Build the HTTP Request with :
	// Process Environment records
	// charset, application, UUID for request identification
	//
    QNetworkRequest httpRequest(m_config.loginUrl);   // Configuration : See main() : QProcessEnvironment::systemEnvironment()
    httpRequest.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json; charset=utf-8"));
    httpRequest.setRawHeader("Accept", "application/json");
    httpRequest.setRawHeader("X-Request-Id", m_requestId.toUtf8());
    httpRequest.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("SecureCloud-Client/") + QCoreApplication::applicationVersion());
    // No Authorization header: the login route is public.

	// SSL/STL configuration : see main() for certifcate definition : caCertPath = "SC_DEV_CA"
	// and QList<QSslCertificate> GatewayConfig::loadCaCertificates() 
	// Reads a PEM file : QString readCaFile(...) returns "" if it worked (certificates in list of `certificates`), otherwise the reason.
    httpRequest.setSslConfiguration(m_sslConfig);
	
    httpRequest.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);   // HTTP/1.1 is enough (contract Q8)
    httpRequest.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    httpRequest.setAttribute(QNetworkRequest::CacheSaveControlAttribute, false);
    // Qt 6 follows some redirections by default: the password could be sent elsewhere. We follow NONE.
    httpRequest.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);

	
    m_timedOut = false;
    m_reply = m_manager.post(httpRequest, AuthJsonMapper::buildLoginBody(loginRequest));
    connect(m_reply, &QNetworkReply::finished, this, &HttpsSessionGateway::onReplyFinished);

    m_deadline.start(m_config.totalTimeoutMs);   // TOTAL time (connection + answer), no retry
	
    // returns immediately: the answer comes through onReplyFinished()
}




void HttpsSessionGateway::onDeadline()  // connected to QTimer m_Deadline->timeout in the constructor
{
    if (m_reply == nullptr) {
        return;
    }
    m_timedOut = true;
    m_reply->abort();   // makes the reply emit finished(): onReplyFinished() will answer SERVER_UNREACHABLE
}



void HttpsSessionGateway::onReplyFinished() // connected to QNetworkReply m_reply->finished in methode login(...)
{
    m_deadline.stop(); // we have a response : stop countdown.

    // Take the reply out of the member FIRST, so that the object is free again whatever happens below.
    QNetworkReply* reply = m_reply;
    m_reply = nullptr; // m_reply is free, 'reply' got the reference of the QNetworkReply
    if (reply == nullptr) {
        return;
    }
    
    /* QNetworkAccessManager documentation :
     * "After the request has finished, it is the responsibility of the user to delete the QNetworkReply object at an appropriate time.
     * Do not directly delete it inside the slot connected to finished(). You can use the deleteLater() function."
	 * (see the destructor as well)
     */ reply->deleteLater();

    /* No HTTP status at all (DNS, TCP, TLS refused, connection cut) or time over: SERVER_UNREACHABLE.
    * The status is the criterion, NOT reply->error().
	* Qt doc: HttpStatusCodeAttribute <int> "Indicates the HTTP status code received from the HTTP server (like 200, 304, 404, 401, etc.)."; 0 if absent.
	*/
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(); 
    if (m_timedOut || !(status > 0) )  {
        finish(AuthResult::failure(AuthError::SERVER_UNREACHABLE), status);
        return;
    }

    const int retryAfter = parseRetryAfter(reply->rawHeader("Retry-After")); // rawHeader get the value of the key passed as raw string.
    const QByteArray body = reply->readAll();

    application::AuthResult jsonResult = AuthJsonMapper::parseLoginResponse(status, retryAfter, body, domain::TimeStamp::now());
    finish(jsonResult, status);

}


void HttpsSessionGateway::finish(const AuthResult& result, int httpStatus)
{
    // Allowed in the log: request id, status, name of the error, duration. NEVER body, password or token.
    qInfo().noquote() << "[gateway] login request_id=" << m_requestId
                      << "status=" << httpStatus
                      << "result=" << (result.ok() ? QStringLiteral("OK")
                                                   : QString::fromStdString(application::toString(result.error())))
                      << "duration_ms=" << m_elapsed.elapsed();
    emit loginFinished(result); // connect &ISessionGateway::loginFinished to &LoginUseCase::onGatewayFinished in LoginUseCase constructor
}

} // namespace infrastructure
