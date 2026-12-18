#include "processmodel.h"
#include <algorithm>
using namespace Qt::StringLiterals;
ProcessModel::ProcessModel(QObject*p):QAbstractListModel(p){}
int ProcessModel::rowCount(const QModelIndex&p)const{return p.isValid()?0:m_visible.size();}
int ProcessModel::count()const{return m_visible.size();}
QVariant ProcessModel::data(const QModelIndex&i,int role)const{if(!i.isValid()||i.row()<0||i.row()>=m_visible.size())return{};const auto &p=m_visible.at(i.row());switch(role){case PidRole:return p.pid;case StartTimeRole:return QVariant::fromValue<qulonglong>(p.startTime);case CpuRole:return p.cpuPercent;case MemoryRole:return QVariant::fromValue<qulonglong>(p.memoryBytes);case UserRole:return p.user;case NameRole:return p.name;default:return{};}}
QHash<int,QByteArray> ProcessModel::roleNames()const{return{{PidRole,"pid"},{StartTimeRole,"startTime"},{CpuRole,"cpu"},{MemoryRole,"memoryBytes"},{UserRole,"user"},{NameRole,"name"}};}
QString ProcessModel::search()const{return m_search;}void ProcessModel::setSearch(const QString&s){if(m_search==s)return;m_search=s;emit searchChanged();rebuild();}
void ProcessModel::sortBy(int c){if(c<0||c>4)return;if(c==m_sortColumn)m_ascending=!m_ascending;else{m_sortColumn=c;m_ascending=c==0||c==1||c==3;}rebuild();}
const QVector<ProcessInfo>&ProcessModel::processes()const{return m_visible;}
void ProcessModel::setProcesses(QVector<ProcessInfo> p){m_all=std::move(p);rebuild();}
void ProcessModel::rebuild(){emit aboutToRefresh();beginResetModel();m_visible.clear();for(const auto&p:m_all)if(m_search.isEmpty()||p.name.contains(m_search,Qt::CaseInsensitive)||p.user.contains(m_search,Qt::CaseInsensitive)||QString::number(p.pid).contains(m_search))m_visible.append(p);
    std::stable_sort(m_visible.begin(),m_visible.end(),[this](const ProcessInfo&a,const ProcessInfo&b){int cmp=0;switch(m_sortColumn){case 0:cmp=a.pid<b.pid?-1:a.pid>b.pid?1:0;break;case 1:cmp=a.name.compare(b.name,Qt::CaseInsensitive);break;case 2:cmp=a.cpuPercent<b.cpuPercent?-1:a.cpuPercent>b.cpuPercent?1:0;break;case 3:cmp=a.memoryBytes<b.memoryBytes?-1:a.memoryBytes>b.memoryBytes?1:0;break;case 4:cmp=a.user.compare(b.user,Qt::CaseInsensitive);break;default:cmp=a.user.compare(b.user,Qt::CaseInsensitive);break;}return m_ascending?cmp<0:cmp>0;});endResetModel();emit countChanged();emit refreshed();}
