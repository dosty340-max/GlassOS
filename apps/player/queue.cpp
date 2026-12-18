#include "queue.h"
#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <algorithm>
using namespace Qt::StringLiterals;
namespace {
const QStringList audioSuffixes={u"aac"_s,u"aiff"_s,u"alac"_s,u"flac"_s,u"m4a"_s,u"mp3"_s,u"ogg"_s,u"opus"_s,u"wav"_s,u"wma"_s};
const QStringList videoSuffixes={u"avi"_s,u"m4v"_s,u"mkv"_s,u"mov"_s,u"mp4"_s,u"mpeg"_s,u"mpg"_s,u"webm"_s,u"wmv"_s};
bool supported(const QFileInfo &f){const QString ext=f.suffix().toLower();return audioSuffixes.contains(ext)||videoSuffixes.contains(ext);}
QString canonical(const QString &p){const QFileInfo f(p);const QString c=f.canonicalFilePath();return c.isEmpty()?f.absoluteFilePath():c;}
}
PlayerQueue::PlayerQueue(QObject*p):QObject(p){}
QStringList PlayerQueue::files()const{return m_files;}int PlayerQueue::index()const{return m_index;}QUrl PlayerQueue::source()const{return m_index>=0&&m_index<m_files.size()?QUrl::fromLocalFile(m_files.at(m_index)):QUrl();}bool PlayerQueue::shuffle()const{return m_shuffle;}int PlayerQueue::repeatMode()const{return m_repeatMode;}
QStringList PlayerQueue::supportedFiles(const QString &folder){QDir dir(folder);QStringList paths;const QFileInfoList list=dir.entryInfoList(QDir::Files|QDir::Readable,QDir::Name|QDir::IgnoreCase);for(const QFileInfo &f:list)if(supported(f))paths.append(f.absoluteFilePath());return paths;}
QStringList PlayerQueue::queueForArguments(const QStringList &args,int *initialIndex){QStringList paths;if(initialIndex)*initialIndex=-1;if(args.isEmpty())return paths;QSet<QString> seen;QString selected;
    for(const QString &arg:args){const QFileInfo info(arg);if(info.isDir()){for(const QString &p:supportedFiles(info.absoluteFilePath())){const QString c=canonical(p);if(!seen.contains(c)){seen.insert(c);paths.append(QFileInfo(p).absoluteFilePath());}}}else if(info.exists()&&supported(info)){const QString p=info.absoluteFilePath();if(args.size()==1){selected=canonical(p);for(const QString &s:supportedFiles(info.absolutePath())){const QString c=canonical(s);if(!seen.contains(c)){seen.insert(c);paths.append(QFileInfo(s).absoluteFilePath());}}}else{const QString c=canonical(p);if(!seen.contains(c)){seen.insert(c);paths.append(p);}}}}
    std::stable_sort(paths.begin(),paths.end(),[](const QString&a,const QString&b){return QString::compare(QFileInfo(a).fileName(),QFileInfo(b).fileName(),Qt::CaseInsensitive)<0;});if(!selected.isEmpty()&&initialIndex)*initialIndex=paths.indexOf(selected);if(initialIndex&&*initialIndex<0&&!paths.isEmpty())*initialIndex=0;return paths;}
void PlayerQueue::openUrls(const QList<QUrl> &urls){QStringList args;for(const QUrl &url:urls)args.append(url.toLocalFile());openArguments(args);}
void PlayerQueue::openArguments(const QStringList &args){int initial=-1;m_files=queueForArguments(args,&initial);m_index=initial;m_order.clear();m_cursor=-1;if(m_index>=0)rebuildOrder(false);emit filesChanged();emit currentChanged();}
void PlayerQueue::rebuildOrder(bool preserve){m_order.clear();for(int i=0;i<m_files.size();++i)m_order.append(i);if(m_shuffle&&m_order.size()>1){for(qsizetype i=m_order.size()-1;i>0;--i){const int j=int(m_random.bounded(quint32(i+1)));std::swap(m_order[i],m_order[j]);}}if(m_index>=0){const int pos=m_order.indexOf(m_index);if(preserve&&pos>=0)m_cursor=pos;else{m_order.removeOne(m_index);m_order.prepend(m_index);m_cursor=0;}}}
void PlayerQueue::setShuffle(bool b){if(m_shuffle==b)return;m_shuffle=b;if(m_index>=0)rebuildOrder(true);emit shuffleChanged();}
void PlayerQueue::setRepeatMode(int mode){mode=std::clamp(mode,0,2);if(m_repeatMode==mode)return;m_repeatMode=mode;emit repeatModeChanged();}
bool PlayerQueue::next(){if(m_files.isEmpty()||m_index<0)return false;if(m_repeatMode==RepeatOne)return true;if(m_shuffle){if(m_cursor+1<m_order.size()){m_index=m_order.at(++m_cursor);emit currentChanged();return true;}if(m_repeatMode!=RepeatAll)return false;rebuildOrder(false);if(m_order.size()<2)return false;m_index=m_order.at(1);m_cursor=1;emit currentChanged();return true;}if(m_index+1<m_files.size()){++m_index;emit currentChanged();return true;}if(m_repeatMode==RepeatAll){m_index=0;emit currentChanged();return true;}return false;}
bool PlayerQueue::previous(){if(m_files.isEmpty()||m_index<0)return false;if(m_shuffle){if(m_cursor>0){m_index=m_order.at(--m_cursor);emit currentChanged();return true;}if(m_repeatMode==RepeatAll&&m_order.size()>1){m_cursor=m_order.size()-1;m_index=m_order.at(m_cursor);emit currentChanged();return true;}return false;}if(m_index>0){--m_index;emit currentChanged();return true;}if(m_repeatMode==RepeatAll){m_index=m_files.size()-1;emit currentChanged();return true;}return false;}
bool PlayerQueue::skipFailed(){const int repeat=m_repeatMode;m_repeatMode=RepeatOff;const bool result=next();m_repeatMode=repeat;return result;}
void PlayerQueue::select(int row){if(row<0||row>=m_files.size()||row==m_index)return;m_index=row;if(m_shuffle)rebuildOrder(false);else{m_order.clear();for(int i=0;i<m_files.size();++i)m_order.append(i);m_cursor=row;}emit currentChanged();}
bool PlayerQueue::canGoNext()const{if(m_files.isEmpty()||m_index<0)return false;if(m_repeatMode==RepeatOne||m_repeatMode==RepeatAll)return true;if(m_shuffle)return m_cursor+1<m_order.size();return m_index+1<m_files.size();}
bool PlayerQueue::canGoPrevious()const{if(m_index<0)return false;if(m_repeatMode==RepeatAll)return true;if(m_shuffle)return m_cursor>0;return m_index>0;}
