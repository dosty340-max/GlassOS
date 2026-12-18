#include "preferences.h"
#include <QCryptographicHash>
#include <algorithm>
using namespace Qt::StringLiterals;
PlayerPreferences::PlayerPreferences(QObject*p):QObject(p){}
double PlayerPreferences::volume()const{return std::clamp(m_settings.value(u"volume"_s,0.7).toDouble(),0.0,1.0);}
void PlayerPreferences::saveVolume(double v){v=std::clamp(v,0.0,1.0);m_settings.setValue(u"volume"_s,v);emit volumeChanged();}
QString PlayerPreferences::positionKey(const QString&p){return u"position/"_s+QString::fromLatin1(QCryptographicHash::hash(p.toUtf8(),QCryptographicHash::Sha256).toHex());}
qint64 PlayerPreferences::rememberedPosition(const QString&p,qint64 duration)const{if(p.isEmpty()||duration<600000)return 0;const qint64 value=m_settings.value(positionKey(p),0).toLongLong();return value>0&&value<duration-3000?value:0;}
void PlayerPreferences::savePosition(const QString&p,qint64 position,qint64 duration){if(p.isEmpty()||duration<600000)return;m_settings.setValue(positionKey(p),std::clamp<qint64>(position,0,duration));}
