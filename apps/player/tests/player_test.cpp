#include "../queue.h"
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
using namespace Qt::StringLiterals;
#include <QTemporaryDir>
#include <QSet>
#include <cstdio>
#include <cstdlib>
static void check(bool b,const char*s){if(!b){std::fprintf(stderr,"FAIL %s\n",s);std::exit(1);}}
static QString name(const QString&p){return QFileInfo(p).fileName();}
static QStringList makeFiles(const QString&dir){QStringList out;for(const QString &f:{QStringLiteral("02.mp3"),QStringLiteral("10.mp4"),QStringLiteral("1.wav"),QStringLiteral("notes.txt")}){QFile file(dir+u"/"_s+f);if(file.open(QIODevice::WriteOnly)){file.write("x");file.close();}out<<file.fileName();}return out;}
int main(int argc,char**argv){QCoreApplication app(argc,argv);QTemporaryDir dir;check(dir.isValid(),"temp dir");const QStringList paths=makeFiles(dir.path());int selected=-1;QStringList listed=PlayerQueue::queueForArguments({paths[0]},&selected);check(listed.size()==3,"single file opens sibling media");check(selected==0,"single opened file selected");check(name(listed[0])=="02.mp3"&&name(listed[1])=="1.wav"&&name(listed[2])=="10.mp4","sorted by name");PlayerQueue q;q.openArguments({paths[0]});check(q.index()==0,"initial");check(q.next()&&name(q.source().toLocalFile())=="1.wav","next");check(q.previous()&&name(q.source().toLocalFile())=="02.mp3","previous");check(!q.previous(),"previous boundary");check(q.next()&&q.next()&&!q.next(),"repeat off ends");q.setRepeatMode(PlayerQueue::RepeatAll);check(q.next()&&name(q.source().toLocalFile())=="02.mp3","repeat all wraps");q.setRepeatMode(PlayerQueue::RepeatOne);const int row=q.index();check(q.next()&&q.index()==row,"repeat one holds current");q.setRepeatMode(PlayerQueue::RepeatOff);q.setShuffle(true);QSet<QString> seen;seen.insert(q.source().toLocalFile());while(q.next())seen.insert(q.source().toLocalFile());check(seen.size()==q.files().size(),"shuffle visits every track once");check(!q.next(),"shuffle has no repeats at end");q.setRepeatMode(PlayerQueue::RepeatAll);check(q.next(),"shuffle repeat all starts a new cycle");PlayerQueue multi;multi.openArguments({paths[1],paths[2]});check(multi.files().size()==2&&name(multi.files()[0])=="1.wav","multiple arguments sorted");return 0;}
