#include "infrastructure/AuthJsonMapper.h"

#include <chrono>
#include <stdexcept>

#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>

namespace infrastructure {

using application::AuthError;
using application::AuthResult;
using application::AuthSession;


/*  Reminder :
 *  ---------
 *  POST /auth/login  ---  (HTTPS, via API_Gateway) *
 * -->  {"login":"alice","password":"..."}
 *
 * <--  200 send a Json file :
 *         {
 *         "access_token":"...",    <-- KEY String
 *         "refresh_token":"...",   <-- KEY String
 *         "expires_in":900,        <-- KEY String
 *
 *         "user":                  <-- Json Object
 *              {"id":"USR1",
 *              "login":"alice",
 *              "role":"STD_USER"}
 *         }
 *  Errors :
 * <--  401 {"error":{"code":"INVALID_CREDENTIALS"}}
 * <--  403 {"error":{"code":"ACCOUNT_DISABLED"}}   (only if the password was okay)
 * <--  5xx, or no answer : network error on the client side
 *
 */


/// @brief helpers : usefull global functions to manage the JSON Object
///        they will be used in the methods of the mapper class
///
namespace {

// The name of the KEY in the JSON file
// This is the place where the key names are written once (snake_case in the contract)
// and then we can use these constances for the reading and writing
// Qt type trick : QLatin1String is defined to manipulate small strings, easy to manipulate quickly
// Value to write in the LoginRequest :
const QLatin1String KEY_LOGIN("login");
const QLatin1String KEY_PASSWORD("password");
const QLatin1String KEY_MFA_CODE("mfa_code"); // (reserved) no mfa for this version

// Values read from the received JSON file :
const QLatin1String KEY_ACCESS_TOKEN("access_token");
const QLatin1String KEY_REFRESH_TOKEN("refresh_token");
const QLatin1String KEY_EXPIRES_IN("expires_in");
const QLatin1String KEY_USER("user");  // JSON Object
// Values read in the JSON Object :
const QLatin1String KEY_USER_ID("id");
const QLatin1String KEY_USER_LOGIN("login");
const QLatin1String KEY_USER_ROLE("role");


AuthResult invalidResponse()
{
    return AuthResult::failure(AuthError::INVALID_RESPONSE);
}

/* **********************************************************
 *
 * Extracxt values from Json
 * From the root of the file :
 * we find :
 *   - 3 literal strings
 *   - a Json object with the user items
 */

/// @brief Status 200: read the body.
///        Any missing, empty or badly typed field => INVALID_RESPONSE.
///
AuthResult parseSuccess(const QByteArray& body, const domain::TimeStamp& now)
{
    // extracting data : load the body from the root of the Json tree
    const QJsonObject root = QJsonDocument::fromJson(body).object();   // not JSON => empty object => fails below
    // Extract the user block object from the data
    const QJsonObject userObject = root.value(KEY_USER).toObject();

    // toString() gives "" if the value is missing or not a string: so "empty" covers all the bad cases.
    const QString accessToken  = root.value(KEY_ACCESS_TOKEN).toString();
    const QString refreshToken = root.value(KEY_REFRESH_TOKEN).toString();
    const int     expiresIn    = root.value(KEY_EXPIRES_IN).toInt();   // 0 if missing or not a number
    // KEY_USER
    const QString userId       = userObject.value(KEY_USER_ID).toString();
    const QString userLogin    = userObject.value(KEY_USER_LOGIN).toString();
    const QString roleName     = userObject.value(KEY_USER_ROLE).toString();

    if (accessToken.isEmpty() || refreshToken.isEmpty() || expiresIn <= 0 || userId.isEmpty() || userLogin.isEmpty())
    {
        return invalidResponse();
    }

    // An unknown role is a failure: NEVER a default role.
    domain::UserRole role;
    if (roleName == QLatin1String("ADMIN"))
        { role = domain::UserRole::ADMIN; }
    else if (roleName == QLatin1String("COORD"))
        { role = domain::UserRole::COORD; }
    else if (roleName == QLatin1String("STD_USER"))
        { role = domain::UserRole::STD_USER; }
    else
        { return invalidResponse(); }

/* Building test :
 * ---------------
 * It builds an active user instance
 * if no exception it can send the AuthResult
 * else : send invalidResponse
 * ----------------------------------
 * */
    // The Domain checks its own rules (login format...) and throws std::invalid_argument.
    try {

        // Test the User construction :
        const domain::User user( domain::UserId(userId.toStdString()),
                                 domain::UserLogin(userLogin.toStdString()),
                                 role, now);   // created_at is not read: the connection time is used (now)

        // Test the timestamp format :
        const domain::TimeStamp expiresAt(now.value() + std::chrono::seconds(expiresIn));

        return AuthResult::success(AuthSession(accessToken.toStdString(), refreshToken.toStdString(), expiresAt, user));
        // the domain rules had been defined in that purpose

    } catch (const std::invalid_argument&) {  // if an error occured
        return invalidResponse();
    }
}

} // namespace of usefull functions



/* *******************************************************
 *    Implement the methods of the json mapper class
 * ******************************************************* */

// Builds the JSON body of POST /auth/login.
QByteArray AuthJsonMapper::buildLoginBody(const application::LoginRequestDTO& request)
{
    QJsonObject object;

    object.insert(KEY_LOGIN, QString::fromStdString(request.login.value()));
    object.insert(KEY_PASSWORD, QString::fromStdString(request.password));
    object.insert(KEY_MFA_CODE, QJsonValue(QJsonValue::Null));   // reserved: null in v0

    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

AuthResult AuthJsonMapper::parseLoginResponse(int httpStatus, int retryAfterSeconds, const QByteArray& body, const domain::TimeStamp& now)
{
    // One answer per HTTP status. Only the success (200) needs the body.
    switch (httpStatus) {
    case 200: return parseSuccess(body, now);
    case 400:
    case 413: return AuthResult::failure(AuthError::INVALID_INPUT);
    case 401: return AuthResult::failure(AuthError::INVALID_CREDENTIALS);
    case 403: return AuthResult::failure(AuthError::ACCOUNT_DISABLED);
    case 429: return AuthResult::failure(AuthError::RATE_LIMITED, retryAfterSeconds); // defaut value retryAfterSeconds=0
    case 500:
    case 502:
    case 503:
    case 504: return AuthResult::failure(AuthError::SERVICE_UNAVAILABLE);
    default:  return invalidResponse();   // 3xx, 415, other 2xx/4xx/5xx...
    }
}

} // namespace infrastructure
