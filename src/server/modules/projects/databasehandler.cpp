/***************************************************************************
 *   Project TupiTube Server                                               *
 *   Project Contact: info@tupitube.com                                    *
 *   Project Website: http://www.tupitube.com                              *
 *                                                                         *
 *   Developers:                                                           *
 *   2025:                                                                 *
 *    Utopian Lab Development Team                                         *
 *   2010:                                                                 *
 *    Gustav Gonzalez                                                      *
 *   ---                                                                   *
 *   KTooN's versions:                                                     *
 *   2006:                                                                 *
 *    David Cuadrado                                                       *
 *    Jorge Cuadrado                                                       *
 *   2003:                                                                 *
 *    Fernado Roldan                                                       *
 *    Simena Dinas                                                         *
 *                                                                         *
 *   License:                                                              *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 *   This program is distributed in the hope that it will be useful,       *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of        *
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         *
 *   GNU General Public License for more details.                          *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program.  If not, see <http://www.gnu.org/licenses/>. *
 ***************************************************************************/
#include "databasehandler.h"
#include "tconfig.h"

#include <QDomDocument>
#include <QFile>
#include <QTextStream>
#include <QDebug>
#include <QDir>

namespace {

QSqlDatabase resolveDatabaseConnection(const QSqlDatabase &memberDb)
{
    if (memberDb.isValid() && memberDb.isOpen())
        return memberDb;

    return QSqlDatabase::database();
}

} // namespace

DatabaseHandler::DatabaseHandler()
{
}

void DatabaseHandler::initDataBase()
{
    TCONFIG->beginGroup("Database");
    QString driver = TCONFIG->value("Driver").toString();
    db = QSqlDatabase::addDatabase(driver);

    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::initDataBase()] - Config file path:" << TCONFIG->configPath();
        qDebug() << "[DatabaseHandler::initDataBase()] - DB Drivers:" << QSqlDatabase::drivers();
    #endif

    if (driver == "QSQLITE") {
        // SQLite: Get database path and name
        QString dbDir = TCONFIG->value("DatabasePath").toString();
        QString dbName = TCONFIG->value("DbName", "tupitube.db").toString();
        QString dbPath = dbDir + "/" + dbName;

        // Create directory if it doesn't exist
        QDir dir(dbDir);
        if (!dir.exists()) {
            #ifdef TUP_DEBUG
                qDebug() << "[DatabaseHandler::initDataBase()] - Creating database directory:" << dbDir;
            #endif
            if (!dir.mkpath(".")) {
                qCritical() << "[DatabaseHandler::initDataBase()] - Failed to create database directory:" << dbDir;
                exit(1);
            }
        }

        #ifdef TUP_DEBUG
            qDebug() << "[DatabaseHandler::initDataBase()] - Using DB driver:" << driver;
            qDebug() << "[DatabaseHandler::initDataBase()] - Using DB path:" << dbPath;
        #endif
        db.setDatabaseName(dbPath);
    } else {
        // MySQL/PostgreSQL: use host, port, credentials
        db.setHostName(TCONFIG->value("Host").toString());
        db.setPort(TCONFIG->value("Port").toInt());
        db.setDatabaseName(TCONFIG->value("DbName").toString());
        db.setUserName(TCONFIG->value("Student").toString());
        db.setPassword(TCONFIG->value("Password").toString());
        if (driver == "QMYSQL")
            db.setConnectOptions("MYSQL_OPT_RECONNECT=1");
    }

    bool ok = db.open();
    if (!ok) {
        QSqlError error = db.lastError();
        #ifdef TUP_DEBUG
               qDebug() << "[DatabaseHandler::initDataBase()] - Fatal Error: Cannot connect to DB server...";
               qDebug() << "[DatabaseHandler::initDataBase()] - Description: " << error.text();
        #endif
        exit(1);
    }

    // Enforce foreign key constraints for SQLite. This PRAGMA is connection-local,
    // so it must be enabled every time the server opens the database.
    if (driver == "QSQLITE") {
        QSqlQuery pragmaQuery(db);
        if (!pragmaQuery.exec("PRAGMA foreign_keys = ON")) {
            #ifdef TUP_DEBUG
                qCritical() << "[DatabaseHandler::initDataBase()] - Cannot enable SQLite foreign keys:"
                            << pragmaQuery.lastError().text();
            #endif
            exit(1);
        }

        if (!pragmaQuery.exec("PRAGMA foreign_keys") || !pragmaQuery.next()
            || pragmaQuery.value(0).toInt() != 1) {
            #ifdef TUP_DEBUG
                qCritical() << "[DatabaseHandler::initDataBase()] - SQLite foreign key enforcement is disabled";
            #endif
            exit(1);
        }

        // Check that the foreign key constraint on tupitube_project.student_id is ON DELETE RESTRICT
        QSqlQuery fkQuery(db);
        fkQuery.exec("PRAGMA foreign_key_list('tupitube_project')");
        bool foundRestrict = false;
        while (fkQuery.next()) {
            QString from = fkQuery.value(3).toString(); // 'from' column
            QString to = fkQuery.value(4).toString();   // 'to' column
            QString onDelete = fkQuery.value(6).toString(); // 'on_delete' column
            if (from == "student_id" && to == "student_id" && onDelete.toUpper() == "RESTRICT") {
                foundRestrict = true;
                break;
            }
        }
        if (!foundRestrict) {
            #ifdef TUP_DEBUG
                qWarning() << "[DatabaseHandler::initDataBase()] - WARNING: Foreign key constraint on tupitube_project.student_id is not ON DELETE RESTRICT. Project ownership integrity is NOT enforced!";
            #endif
        }
    }

    // Check if tables exist, create them if not
    // (Schema creation is now handled by DatabaseHandler in TupServerWindow)

    // Now that tables are created, check foreign key constraints only if the table exists
    if (driver == "QSQLITE") {
        QStringList tables = db.tables();
        if (tables.contains("tupitube_project")) {
            QSqlQuery fkQuery(db);
            fkQuery.exec("PRAGMA foreign_key_list('tupitube_project')");
            bool foundRestrict = false;
            while (fkQuery.next()) {
                QString from = fkQuery.value(3).toString(); // 'from' column
                QString to = fkQuery.value(4).toString();   // 'to' column
                QString onDelete = fkQuery.value(6).toString(); // 'on_delete' column
                if (from == "student_id" && to == "student_id" && onDelete.toUpper() == "RESTRICT") {
                    foundRestrict = true;
                    break;
                }
            }
            if (!foundRestrict) {
                #ifdef TUP_DEBUG
                    qWarning() << "[DatabaseHandler::initDataBase()] - WARNING: Foreign key constraint on tupitube_project.student_id is not ON DELETE RESTRICT. Project ownership integrity is NOT enforced!";
                #endif
            }
        }
    }

    TCONFIG->endGroup(); // Database
}

bool DatabaseHandler::createDatabaseSchema()
{
    // QSqlDatabase db = QSqlDatabase::database();
    QSqlQuery query(db);
    auto execSchemaStatement = [&query](const QString &statement) {
        if (query.exec(statement))
            return true;

        qCritical() << "[DatabaseHandler::createDatabaseSchema()] - Schema statement failed:"
                    << query.lastError().text();
        return false;
    };

    // Create class table
    QString createClassTable =
        "CREATE TABLE IF NOT EXISTS tupitube_class ("
        "class_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "name VARCHAR(50) NOT NULL,"
        "year INTEGER NOT NULL,"
        "description TEXT"
        ")";
    if (!execSchemaStatement(createClassTable))
        return false;

    // Create period table
    QString createPeriodTable =
        "CREATE TABLE IF NOT EXISTS tupitube_period ("
        "period_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "name VARCHAR(50) NOT NULL,"
        "year INTEGER NOT NULL,"
        "start_date DATE,"
        "end_date DATE"
        ")";
    if (!execSchemaStatement(createPeriodTable))
        return false;

    // Create tupitube_student table (updated: uses class_id)
    QString createStudentTable =
        "CREATE TABLE IF NOT EXISTS tupitube_student ("
        "student_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "name VARCHAR(100),"
        "studentname VARCHAR(50) NOT NULL UNIQUE,"
        "password VARCHAR(255) NOT NULL,"
        "is_enabled INTEGER DEFAULT 1,"
        "is_creator INTEGER DEFAULT 1,"
        "projects_public_policy INTEGER DEFAULT 0,"
        "files_public_policy INTEGER DEFAULT 0,"
        "works_public_policy INTEGER DEFAULT 0,"
        "class_id INTEGER,"
        "created_at DATETIME DEFAULT (datetime('now')),"
        "updated_at DATETIME DEFAULT (datetime('now')),"
        "FOREIGN KEY (class_id) REFERENCES tupitube_class(class_id)"
        ")";
    if (!execSchemaStatement(createStudentTable))
        return false;

    // Create tupitube_project table (updated: render tracking fields)
    QString createProjectTable =
        "CREATE TABLE IF NOT EXISTS tupitube_project ("
        "project_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "title VARCHAR(100) NOT NULL,"
        "description TEXT,"
        "student_id INTEGER NOT NULL,"
        "filename VARCHAR(255) NOT NULL,"
        "is_public INTEGER DEFAULT 0,"
        "is_shared INTEGER DEFAULT 0,"
        "class_id INTEGER,"
        "period_id INTEGER,"
        "group_project INTEGER DEFAULT 0,"
        "current_revision INTEGER NOT NULL DEFAULT 0 CHECK (current_revision >= 0),"
        "snapshot_revision INTEGER NOT NULL DEFAULT 0 CHECK (snapshot_revision >= 0),"
        "saved_revision INTEGER NOT NULL DEFAULT 0 CHECK (saved_revision >= 0),"
        "snapshot_checksum TEXT,"
        "snapshot_updated_at DATETIME,"
        "created_at DATETIME DEFAULT (datetime('now')),"
        "updated_at DATETIME DEFAULT (datetime('now')),"
        "last_rendered_at DATETIME,"
        "FOREIGN KEY (student_id) REFERENCES tupitube_student(student_id) ON DELETE RESTRICT,"
        "FOREIGN KEY (class_id) REFERENCES tupitube_class(class_id),"
        "FOREIGN KEY (period_id) REFERENCES tupitube_period(period_id)"
        ")";
    if (!execSchemaStatement(createProjectTable))
        return false;

    // Existing installations need an explicit migration because
    // CREATE TABLE IF NOT EXISTS does not add newly introduced columns.
    // When saved_revision is first introduced, initialize it to the current
    // authoritative revision so upgrading an already durable project does not
    // manufacture a false unsaved state.
    QSqlDatabase schemaConnection = resolveDatabaseConnection(db);
    const QSqlRecord projectRecord =
        schemaConnection.record(QStringLiteral("tupitube_project"));
    const bool hasSavedRevision =
        projectRecord.indexOf(QStringLiteral("saved_revision")) >= 0;

    if (!hasSavedRevision) {
        QSqlQuery migrationQuery(schemaConnection);
        if (!migrationQuery.exec(
                "ALTER TABLE tupitube_project "
                "ADD COLUMN saved_revision INTEGER NOT NULL DEFAULT 0")) {
            qCritical() << "[DatabaseHandler::createDatabaseSchema()] - Cannot add saved_revision:"
                        << migrationQuery.lastError().text();
            return false;
        } else if (!migrationQuery.exec(
                       "UPDATE tupitube_project "
                       "SET saved_revision = current_revision")) {
            qCritical() << "[DatabaseHandler::createDatabaseSchema()] - Cannot initialize saved_revision:"
                        << migrationQuery.lastError().text();
            return false;
        }
    }

    // Create project_student join table
    QString createProjectStudentTable =
        "CREATE TABLE IF NOT EXISTS tupitube_project_student ("
        "project_id INTEGER NOT NULL,"
        "student_id INTEGER NOT NULL,"
        "PRIMARY KEY (project_id, student_id),"
        "FOREIGN KEY (project_id) REFERENCES tupitube_project(project_id),"
        "FOREIGN KEY (student_id) REFERENCES tupitube_student(student_id)"
        ")";
    if (!execSchemaStatement(createProjectStudentTable))
        return false;

    // Create tupitube_chat table
    QString createChatTable =
        "CREATE TABLE IF NOT EXISTS tupitube_chat ("
        "chat_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "project_id INTEGER,"
        "student_id INTEGER NOT NULL,"
        "studentname VARCHAR(50) NOT NULL,"
        "message TEXT NOT NULL,"
        "message_type VARCHAR(20) DEFAULT 'chat',"
        "created_at DATETIME DEFAULT (datetime('now')),"
        "FOREIGN KEY (student_id) REFERENCES tupitube_student(student_id) ON DELETE RESTRICT,"
        "FOREIGN KEY (project_id) REFERENCES tupitube_project(project_id) ON DELETE RESTRICT"
        ");";
    if (!execSchemaStatement(createChatTable))
        return false;

    // Create tupitube_collection table
    QString createCollectionTable =
        "CREATE TABLE IF NOT EXISTS tupitube_collection ("
        "collection_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "parent_id INTEGER,"
        "type VARCHAR(20),"
        "title VARCHAR(100),"
        "topics TEXT,"
        "description TEXT,"
        "student_id INTEGER NOT NULL,"
        "is_public INTEGER DEFAULT 0,"
        "visits INTEGER DEFAULT 0,"
        "likes INTEGER DEFAULT 0,"
        "project_id INTEGER,"
        "path VARCHAR(255),"
        "slug VARCHAR(100),"
        "created_at DATETIME DEFAULT (datetime('now')),"
        "updated_at DATETIME DEFAULT (datetime('now')),"
        "FOREIGN KEY (student_id) REFERENCES tupitube_student(student_id),"
        "FOREIGN KEY (project_id) REFERENCES tupitube_project(project_id),"
        "FOREIGN KEY (parent_id) REFERENCES tupitube_collection(collection_id)"
        ")";
    if (!execSchemaStatement(createCollectionTable))
        return false;

    // Create tupitube_work table
    QString createWorkTable =
        "CREATE TABLE IF NOT EXISTS tupitube_work ("
        "work_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "project_id INTEGER,"
        "collection_id INTEGER,"
        "type_id INTEGER,"
        "type VARCHAR(20),"
        "title VARCHAR(100),"
        "content TEXT,"
        "topics TEXT,"
        "tags TEXT,"
        "description TEXT,"
        "student_id INTEGER,"
        "filename VARCHAR(255),"
        "is_public INTEGER DEFAULT 0,"
        "enabled INTEGER DEFAULT 1,"
        "visits INTEGER DEFAULT 0,"
        "duration INTEGER DEFAULT 0,"
        "portrait INTEGER DEFAULT 0,"
        "mobile INTEGER DEFAULT 0,"
        "rendered INTEGER DEFAULT 0,"
        "uploaded INTEGER DEFAULT 0,"
        "created_at DATETIME DEFAULT (datetime('now')),"
        "updated_at DATETIME DEFAULT (datetime('now')),"
        "FOREIGN KEY (project_id) REFERENCES tupitube_project(project_id),"
        "FOREIGN KEY (collection_id) REFERENCES tupitube_collection(collection_id),"
        "FOREIGN KEY (student_id) REFERENCES tupitube_student(student_id)"
        ")";
    if (!execSchemaStatement(createWorkTable))
        return false;

    // Create tupitube_collaboration table
    QString createCollaborationTable =
        "CREATE TABLE IF NOT EXISTS tupitube_collaboration ("
        "collaboration_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "project_id INTEGER NOT NULL,"
        "student_id INTEGER NOT NULL,"
        "permission_level INTEGER DEFAULT 1,"
        "FOREIGN KEY (project_id) REFERENCES tupitube_project(project_id),"
        "FOREIGN KEY (student_id) REFERENCES tupitube_student(student_id)"
        ")";
    if (!execSchemaStatement(createCollaborationTable))
        return false;

    // Create tupitube_grade table
    QString createGradeTable =
        "CREATE TABLE IF NOT EXISTS tupitube_grade ("
        "grade_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "project_id INTEGER NOT NULL,"
        "student_id INTEGER NOT NULL,"
        "teacher_student_id INTEGER NOT NULL DEFAULT 0,"
        "period_id INTEGER,"
        "class_id INTEGER,"
        "grade TEXT NOT NULL,"
        "comments TEXT,"
        "created_at DATETIME DEFAULT (datetime('now')),"
        "updated_at DATETIME DEFAULT (datetime('now')),"
        "UNIQUE(project_id, student_id, teacher_student_id, period_id, class_id),"
        "FOREIGN KEY (project_id) REFERENCES tupitube_project(project_id),"
        "FOREIGN KEY (student_id) REFERENCES tupitube_student(student_id)"
        ")";
    if (!execSchemaStatement(createGradeTable))
        return false;

    // Durable command journal used for restart-safe idempotency.
    QString createProjectCommandTable =
        "CREATE TABLE IF NOT EXISTS tupitube_project_command ("
        "project_id INTEGER NOT NULL,"
        "command_id TEXT NOT NULL,"
        "student_id INTEGER,"
        "client_id TEXT,"
        "command_type VARCHAR(100),"
        "base_revision INTEGER NOT NULL DEFAULT 0 CHECK (base_revision >= 0),"
        "depends_on_command_id TEXT,"
        "request_hash TEXT,"
        "status VARCHAR(20) NOT NULL CHECK (status IN ('received','queued','processing','committed','rejected','failed')),"
        "error_code VARCHAR(100),"
        "message TEXT,"
        "committed_revision INTEGER CHECK (committed_revision IS NULL OR committed_revision >= 0),"
        "created_at DATETIME NOT NULL DEFAULT (datetime('now')),"
        "updated_at DATETIME NOT NULL DEFAULT (datetime('now')),"
        "completed_at DATETIME,"
        "PRIMARY KEY (project_id, command_id),"
        "FOREIGN KEY (project_id) REFERENCES tupitube_project(project_id) ON DELETE RESTRICT,"
        "FOREIGN KEY (student_id) REFERENCES tupitube_student(student_id) ON DELETE SET NULL,"
        "FOREIGN KEY (project_id, depends_on_command_id) REFERENCES tupitube_project_command(project_id, command_id) ON DELETE RESTRICT,"
        "CHECK ((status = 'committed' AND committed_revision IS NOT NULL) OR (status <> 'committed' AND committed_revision IS NULL))"
        ")";
    if (!execSchemaStatement(createProjectCommandTable))
        return false;

    QString createProjectEventTable =
        "CREATE TABLE IF NOT EXISTS tupitube_project_event ("
        "event_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "event_uuid TEXT NOT NULL UNIQUE,"
        "project_id INTEGER NOT NULL,"
        "command_id TEXT NOT NULL,"
        "revision INTEGER NOT NULL CHECK (revision > 0),"
        "event_index INTEGER NOT NULL DEFAULT 0 CHECK (event_index >= 0),"
        "event_type VARCHAR(100) NOT NULL,"
        "payload TEXT,"
        "created_at DATETIME NOT NULL DEFAULT (datetime('now')),"
        "FOREIGN KEY (project_id) REFERENCES tupitube_project(project_id) ON DELETE RESTRICT,"
        "FOREIGN KEY (project_id, command_id) REFERENCES tupitube_project_command(project_id, command_id) ON DELETE RESTRICT,"
        "UNIQUE (project_id, revision, event_index)"
        ")";
    if (!execSchemaStatement(createProjectEventTable))
        return false;

    if (!execSchemaStatement("CREATE INDEX IF NOT EXISTS idx_project_command_status ON tupitube_project_command(project_id, status)")
        || !execSchemaStatement("CREATE INDEX IF NOT EXISTS idx_project_command_dependency ON tupitube_project_command(project_id, depends_on_command_id)")
        || !execSchemaStatement("CREATE INDEX IF NOT EXISTS idx_project_command_revision ON tupitube_project_command(project_id, committed_revision)")
        || !execSchemaStatement("CREATE INDEX IF NOT EXISTS idx_project_event_revision ON tupitube_project_event(project_id, revision, event_index)")
        || !execSchemaStatement("CREATE INDEX IF NOT EXISTS idx_project_event_command ON tupitube_project_event(project_id, command_id)"))
        return false;

    return true;
}

DatabaseHandler::~DatabaseHandler()
{
}

QString DatabaseHandler::incomingFolderID(const QString &uid, const QString &type) const
{
    QString folderID = "";
    QString typeKey = type.toLower();
    QString sql = "SELECT collection_id FROM tupitube_collection WHERE student_id=" + uid
            + " AND title='Incoming " + type + "' AND type='" + typeKey + "'";
    QSqlQuery query(sql);

    if (query.next() && query.first())
        folderID = query.value(0).toString();

    query.clear();

    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::incomingFolderID()] - SQL: " << sql;
    #endif

    return folderID;
}

QString DatabaseHandler::worksPublicPolicy(const QString &owner) const
{
    if (owner.compare("anonymous") == 0) 
        return "true";

    QString isPublic = "false";
    QString sql = "SELECT works_public_policy FROM tupitube_student WHERE student_id=" + owner;
    QSqlQuery query(sql);
    if (query.next() && query.first())
        isPublic = query.value(0).toString();
    query.clear();

    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::worksPublicPolicy()] - SQL: " << sql;
    #endif

    return isPublic;
}

QString DatabaseHandler::projectKey(const QString &filename) const
{
    QString projectID = "";
    QString sql = "SELECT project_id FROM tupitube_project WHERE filename='" + filename + "'";
    QSqlQuery query(sql);
    if (query.next() && query.first())
        projectID = query.value(0).toString();
    query.clear();

    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::projectKey()] - SQL: " << sql;
    #endif

    return projectID;
}

bool DatabaseHandler::addProject(const NetProject *project)
{
    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::addProject()]";
    #endif

    QString owner = QString::number(project->owner());
    QString isPublic = "false";
    QString isShared = "false";

    QString sql = "SELECT files_public_policy, projects_public_policy FROM tupitube_student WHERE student_id=" + owner;
    QSqlQuery query(sql);
    if (query.next() && query.first()) {
        isPublic = query.value(0).toString();
        isShared = query.value(1).toString();
    }
    query.clear();

    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::addProject()] - SQL: " << sql;
    #endif

    // Optional fields: <= 0 means NULL (unassigned)
    const int classId = project->property("class_id").toInt();
    const int periodId = project->property("period_id").toInt();
    bool groupProject = project->property("group_project").toBool();
    QList<int> studentIds = project->property("student_ids").value<QList<int>>();

    QString name = project->getName().replace("'", "\\'");
    QString description = project->getDescription().replace("'", "\\'");

    sql = "INSERT INTO tupitube_project (title, description, student_id, filename, is_public, is_shared, class_id, period_id, group_project, created_at, updated_at) VALUES(";
    sql += "'" + name + "', ";
    sql += "'" + description + "', ";
    sql += owner + ", ";
    sql += "'" + project->filename() + "', ";
    sql += isPublic + ", ";
    sql += isShared + ", ";
    sql += (classId > 0) ? (QString::number(classId) + ", ") : QString("NULL, ");
    sql += (periodId > 0) ? (QString::number(periodId) + ", ") : QString("NULL, ");
    sql += (groupProject ? "1" : "0") + QString(", ");
    sql += "datetime('now'), ";
    sql += "datetime('now'))";

    #ifdef TUP_DEBUG
        qDebug() << "DatabaseHandler::addProject() SQL: " << sql;
    #endif

    bool isOk = query.exec(sql);
    if (!isOk) return false;

    // If group project, insert into project_student
    if (groupProject && !studentIds.isEmpty()) {
        // Get the last inserted project_id
        int projectId = -1;
        QSqlQuery lastIdQuery("SELECT last_insert_rowid()");
        if (lastIdQuery.next()) {
            projectId = lastIdQuery.value(0).toInt();
        }
        for (int studentId : studentIds) {
            QSqlQuery psQuery;
            QString psSql = QString("INSERT INTO tupitube_project_student (project_id, student_id) VALUES (%1, %2)").arg(projectId).arg(studentId);
            psQuery.exec(psSql);
        }
    }
    return true;
}

QString DatabaseHandler::getStudentID(const QString &studentname) const
{
    QString uid = "1";

    if (studentname.compare("anonymous") != 0) {
        QSqlQuery query;
        query.exec("SELECT id FROM student WHERE studentname='" + studentname + "'");
        if (query.next()) {
            uid = query.value(0).toString();
            qDebug() << "[DatabaseHandler::getStudentID()] - UID: " <<  uid;
        } else {
            #ifdef TUP_DEBUG
                qDebug() << "[DatabaseHandler::getStudentID()] - Fatal Error: Invalid studentname -> " << studentname;
            #endif
        }
    }

    return uid;
}

bool DatabaseHandler::addWork(const QString &projectID, const QString &type, const QString &owner, const QString &title, 
                              const QString &topics, const QString &desc, const QString &filename, bool portrait)
{
    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::addWork()]";
        qDebug() << "[DatabaseHandler::addWork()] - projectID: " << projectID;
        qDebug() << "[DatabaseHandler::addWork()] - owner: " << owner;
    #endif

    QString isPortrait = (portrait) ? "TRUE" : "FALSE";

    QString collectionID = "";
    if (type.compare("animation") == 0) {
        collectionID = incomingFolderID(owner, "Animations");
    } else if (type.compare("image") == 0) {
        collectionID = incomingFolderID(owner, "Images");
    }

    QString isPublic = worksPublicPolicy(owner);

    QString workTitle = title;
    QString workTopics = topics;
    QString workDescription = desc;

    // Updated for new schema: type_id, tags, enabled, visits, duration, mobile, rendered, uploaded
    QString sql = "INSERT INTO tupitube_work (project_id, collection_id, type_id, type, title, content, topics, tags, description, student_id, filename, is_public, enabled, visits, duration, portrait, mobile, rendered, uploaded, created_at, updated_at) VALUES(";
    sql += projectKey(projectID) + ", ";
    sql += collectionID + ", ";
    sql += "NULL, "; // type_id (not provided)
    sql += "'" + type + "', ";
    sql += "'" + workTitle.replace("'", "''") + "', ";
    sql += "NULL, "; // content (not provided)
    sql += "'" + workTopics.replace("'", "") + "', ";
    sql += "'', "; // tags (not provided)
    sql += "'" + workDescription.replace("'", "''") + "', ";
    sql += owner + ", ";
    sql += "'" + filename + "', ";
    sql += isPublic + ", ";
    sql += "1, "; // enabled
    sql += "0, "; // visits
    sql += "0, "; // duration
    sql += isPortrait + ", ";
    sql += "0, 0, 0, "; // mobile, rendered, uploaded
    sql += "datetime('now'), ";
    sql += "datetime('now'))";

    QSqlQuery query;
    bool isOk = query.exec(sql);

    #ifdef TUP_DEBUG
        qWarning() << "[DatabaseHandler::addWork()] - SQL: " << sql;
    #endif

    return isOk;
}

bool DatabaseHandler::addStoryFrame(const QString &storyboard, const QString &id, const QString &owner, const QString &title, 
                                    const QString &topics, const QString &description, const QString &filename, const QString &duration)
{
    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::addStoryFrame()]";
    #endif

    QString projectID = projectKey(id);

    if (projectID.length() == 0) {
        #ifdef TUP_DEBUG
               qDebug() << "[DatabaseHandler::addStoryFrame()] - Fatal Error: project_id key couldn't be found!";
        #endif
        return false;
    }

        QString isPublic = worksPublicPolicy(owner);

        QString workTitle = title;
        QString workTopics = topics;
        QString workDescription = description;

        // Updated for new schema
        QString sql = "INSERT INTO tupitube_work (project_id, collection_id, type_id, type, title, content, topics, tags, description, student_id, filename, is_public, enabled, visits, duration, portrait, mobile, rendered, uploaded, created_at, updated_at) VALUES(";
        sql += projectID + ", ";
        sql += storyboard + ", ";
        sql += "NULL, "; // type_id
        sql += "'frame', ";
        sql += "'" + workTitle.replace("'", "\\'") + "', ";
        sql += "NULL, "; // content
        sql += "'" + workTopics.replace("'", "") + "', ";
        sql += "'', "; // tags
        sql += "'" + workDescription.replace("'", "\\'") + "', ";
        sql += owner + ", ";
        sql += "'" + filename + "', ";
        sql += isPublic + ", ";
        sql += "1, "; // enabled
        sql += "0, "; // visits
        sql += "'" + duration + "', ";
        sql += "0, 0, 0, 0, "; // portrait, mobile, rendered, uploaded
        sql += "datetime('now'), ";
        sql += "datetime('now'))";

        QSqlQuery query;
        bool isOk = query.exec(sql);

        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::addStoryFrame()] - SQL: " << sql;
        #endif

        return isOk;
}

bool DatabaseHandler::addStoryboard(const QString &id, const QString &owner, const QString &title, const QString &topics, const QString &description, const QString &path)
{
    QString projectID = projectKey(id);

    if (projectID.length() == 0) {
        #ifdef TUP_DEBUG
               qDebug() << "[DatabaseHandler::addStoryboard()] - Fatal Error: project_id key couldn't be found!";
        #endif
        return false;
    }

    QString incomingFolder = incomingFolderID(owner, "Storyboards");

    if (incomingFolder.length() == 0) {
        #ifdef TUP_DEBUG
               qDebug() << "[DatabaseHandler::addStoryboard()] - Fatal Error: Storyboard incoming folder doesn't exist for student " << owner;
        #endif
        return false;
    }

    QString isPublic = worksPublicPolicy(owner);
    QString slug = title.toLower();
    slug.replace(QString(" "), QString("-"));
    int i = 0;
    while (true) {
           if (slugExists(slug, owner)) {
               slug += "-" + QString::number(i);
               i++;
           } else {
               break;
           }
    }

    QString workTitle = title;
    QString workTopics = topics;
    QString workDescription = description;

        QString sql = "INSERT INTO tupitube_collection (parent_id, type, title, topics, description, student_id, is_public, visits, likes, project_id, path, created_at, updated_at, slug) VALUES(";
        sql += incomingFolder + ", ";
        sql += "'story', ";
        sql += "'" + workTitle.replace("'", "\\'") + "', ";
        sql += "'" + workTopics.replace("'", "") + "', ";
        sql += "'" + workDescription.replace("'", "\\'") + "', ";
        sql += owner + ", ";
        sql += isPublic + ", ";
        sql += "0, 0, ";
        sql += projectID + ", ";
        sql += "'" + path + "', ";
        sql += "datetime('now'), ";
        sql += "datetime('now'), ";
        sql += "'" +  slug + "')";

        QSqlQuery query;
        bool isOk = query.exec(sql);

        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::addStoryboard()] - SQL: " << sql;
        #endif

        return isOk;
}

bool DatabaseHandler::slugExists(const QString &slug, const QString &owner)
{
    QString sql = "SELECT count(*) FROM tupitube_collection WHERE slug='" + slug + "' AND student_id=" + owner;

    int count = -1; 
    QSqlQuery query = QSqlQuery(sql);
    if (query.next() && query.first())
        count = query.value(0).toInt();
    query.clear();

    #ifdef TUP_DEBUG
        qWarning() << "[DatabaseHandler::slugExists()] - SQL: " << sql;
    #endif

    if (count == 0)
        return false;

    return true;
}

QString DatabaseHandler::storyboardID(const QString &uid, const QString &directory) const
{
    QString id = "-1";
    QString sql = "SELECT collection_id FROM tupitube_collection WHERE student_id=" + uid + " AND path ='" + directory + "'";

    QSqlQuery query = QSqlQuery(sql);
    if (query.next() && query.first())
        id = query.value(0).toString();
    query.clear();

    #ifdef TUP_DEBUG
        qWarning() << "[DatabaseHandler::storyboardID()] - SQL: " << sql;
    #endif

    return id;
}

QList< DatabaseHandler::ProjectInfo> DatabaseHandler::studentProjects(int studentID, const QString &login)
{
    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::studentProjects()]";
    #endif

    QList<DatabaseHandler::ProjectInfo> list;
    QString sql = "SELECT p.title, p.description, p.filename, p.created_at, p.class_id, c.name, p.period_id, per.name, p.group_project "
                  "FROM tupitube_project p "
                  "LEFT JOIN tupitube_class c ON p.class_id = c.class_id "
                  "LEFT JOIN tupitube_period per ON p.period_id = per.period_id "
                  "WHERE p.student_id=" + QString::number(studentID) + " ORDER BY p.created_at DESC";
    QSqlQuery query(sql);
    while (query.next()) {
        DatabaseHandler::ProjectInfo record;
        record.title = query.value(0).toString();
        record.owner = login;
        record.description = query.value(1).toString();
        record.file = query.value(2).toString();
        QDateTime date = query.value(3).toDateTime();
        record.date = date.toString("dd/MM/yyyy hh:mm");
        record.classId = query.value(4).toInt();
        record.className = query.value(5).toString();
        record.periodId = query.value(6).toInt();
        record.periodName = query.value(7).toString();
        record.groupProject = query.value(8).toBool();
        list.append(record);
    }
    query.clear();
    #ifdef TUP_DEBUG
        qWarning() << "[DatabaseHandler::studentProjects()] - SQL: " << sql;
    #endif
    return list;
}

QList< DatabaseHandler::ProjectInfo> DatabaseHandler::partnerProjects(int studentID)
{
    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::partnerProjects()]";
    #endif

    QList<DatabaseHandler::ProjectInfo> list;
    QList<QString> projects;

    QString sql = "SELECT project_id FROM tupitube_collaboration WHERE student_id=" + QString::number(studentID);
    QSqlQuery query(sql);
    while (query.next()) {
           QString projectID = query.value(0).toString();
           projects.append(projectID);
    }
    query.clear();

    #ifdef TUP_DEBUG
        qWarning() << "[DatabaseHandler::partnerProjects()] - SQL: " << sql;
    #endif

    for (int i=0; i < projects.size(); i++) {
         QSqlQuery query("SELECT title, description, student_id, filename, created_at FROM tupitube_project WHERE project_id=" + projects.at(i));
         QString name = "";
         QString description = "";
         QString date = "";

         while (query.next()) {
                DatabaseHandler::ProjectInfo record;
                record.title = query.value(0).toString();
                record.description = query.value(1).toString();
                QString owner = query.value(2).toString();
                record.owner = studentLogin(owner);
                record.file = query.value(3).toString();
                QDateTime date = query.value(4).toDateTime();
                record.date = date.toString("dd/MM/yyyy hh:mm"); 

                list.append(record);
         }
         query.clear();

         #ifdef TUP_DEBUG
             qWarning() << "[DatabaseHandler::partnerProjects()] - SQL: " << sql;
         #endif
    }

    return list;
}

bool DatabaseHandler::accessIsConfirmed(const QString &projectID, int studentID)
{
    QString uid = QString::number(studentID);

    QString sql = "SELECT count(*) FROM tupitube_project WHERE project_id=" + projectID + " AND student_id=" + uid;
    QSqlQuery query(sql);

    #ifdef TUP_DEBUG
        qWarning() << "[DatabaseHandler::accessIsConfirmed()] - SQL: " << sql;
    #endif

    if (query.first()) {
        int count = query.value(0).toInt();
        query.clear();
        if (count == 1)
            return true;
    }

    sql = "SELECT count(*) FROM tupitube_collaboration WHERE student_id=" + uid + " AND project_id=" + projectID;
    query = QSqlQuery(sql);
    if (query.first()) {
        int count = query.value(0).toInt();
        query.clear();
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::accessIsConfirmed()] - SQL: " << sql;
        #endif
        if (count == 1)
            return true;
    }

    return false;
}

QString DatabaseHandler::studentLogin(const QString &owner) const
{
    QString login = "unknown";
 
    QString sql = "SELECT studentname FROM tupitube_student WHERE student_id=" + owner;
    QSqlQuery query(sql);
    if (query.first())
        login = query.value(0).toString();
    query.clear();

    #ifdef TUP_DEBUG
        qWarning() << "[DatabaseHandler::studentLogin()] - SQL: " << sql;
    #endif

    return login;
}

QString DatabaseHandler::studentID(const QString &login) const
{
    QString id = "unknown";

    QString sql = "SELECT student_id FROM tupitube_student WHERE studentname='" + login + "'";
    QSqlQuery query(sql);
    if (query.first())
        id = query.value(0).toString();
    query.clear();

    #ifdef TUP_DEBUG
        qWarning() << "[DatabaseHandler::studentID()] - SQL: " << sql;
    #endif

    return id;
}

QString DatabaseHandler::exists(const QString &filename, const QString &ownerID) const
{
    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::exists()]";
    #endif

    QString sql = "SELECT project_id FROM tupitube_project WHERE filename='" + filename + "' AND student_id=" + ownerID;
    QSqlQuery query(sql);
    QString id = "";
    if (query.first())
        id = query.value(0).toString();
    query.clear();

    #ifdef TUP_DEBUG
        qWarning() << "[DatabaseHandler::exists()] - SQL: " << sql;
    #endif

    if (id.length() > 0)
        return id;

    return "-1"; 
}

int DatabaseHandler::count(const QString &sql)
{
    QSqlQuery query(sql);
    int total = 0;
    if (query.first())
        total = query.value(0).toInt();
    query.clear();

    #ifdef TUP_DEBUG
        qWarning() << "[DatabaseHandler::count()] - SQL: " << sql;
    #endif

    return total;
}

// This method shouldn't be necessary
bool DatabaseHandler::addLog(const QString &type, const QString &filename, const QString &ip)
{
    QSqlQuery query;
    QString sql = "";

    sql = "INSERT INTO tupitube_log (type, filename, ip, date) VALUES(";
    sql += "'" + type + "', ";
    sql += "'" + filename + "', ";
    sql += "'" + ip + "', ";
    sql += "datetime('now'))";

    #ifdef TUP_DEBUG
        qWarning() << "[DatabaseHandler::addLog()] - SQL: " << sql;
    #endif

    bool isOk = query.exec(sql);

    return isOk;
}

QList<DatabaseHandler::StudentInfo> DatabaseHandler::getAllStudents() const
{
    QList<StudentInfo> students;
    QSqlQuery query("SELECT u.student_id, u.name, u.class_id, c.name as class_name, u.studentname, u.password, u.is_enabled, u.is_creator FROM tupitube_student u LEFT JOIN tupitube_class c ON u.class_id = c.class_id ORDER BY u.studentname");
    while (query.next()) {
        StudentInfo student;
        student.studentId    = query.value(0).toInt();
        student.name      = query.value(1).toString();
        student.classId   = query.value(2).toInt();
        student.className = query.value(3).toString();
        student.studentname  = query.value(4).toString();
        student.password  = query.value(5).toString();
        student.isEnabled = query.value(6).toBool();
        student.isCreator = query.value(7).toBool();
        students.append(student);
    }
    return students;
}

bool DatabaseHandler::addStudent(const QString &studentname, const QString &name, const QString &password, bool isEnabled, bool isCreator, int classId)
{
    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::addStudent()] - Creating student:"
                 << studentname << "classId:" << classId
                 << "enabled:" << isEnabled << "creator:" << isCreator;
    #endif

    if (studentnameExists(studentname)) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::addStudent()] - Student name already exists:"
                       << studentname;
        #endif
        return false;
    }

    QSqlQuery query;
    query.prepare("INSERT INTO tupitube_student (studentname, name, password, is_enabled, is_creator, class_id) "
                  "VALUES (?, ?, ?, ?, ?, ?)");
    query.addBindValue(studentname);
    query.addBindValue(name);
    query.addBindValue(password);
    query.addBindValue(isEnabled ? 1 : 0);
    query.addBindValue(isCreator ? 1 : 0);
    if (classId > 0)
        query.addBindValue(classId);
    else
        query.addBindValue(QVariant(QVariant::Int));

    const bool success = query.exec();
    #ifdef TUP_DEBUG
        if (success) {
            qDebug() << "[DatabaseHandler::addStudent()] - Student created:" << studentname;
        } else {
            qWarning() << "[DatabaseHandler::addStudent()] - Insert failed for:"
                       << studentname << query.lastError().text();
        }
    #endif

    return success;
}

bool DatabaseHandler::updateStudent(int studentId, const QString &studentname, const QString &name, const QString &password, bool isEnabled, bool isCreator, int classId)
{
    QSqlQuery query;
    if (password.isEmpty()) {
        query.prepare("UPDATE tupitube_student SET studentname=?, name=?, is_enabled=?, is_creator=?, class_id=?, updated_at=datetime('now') WHERE student_id=?");
        query.addBindValue(studentname);
        query.addBindValue(name);
        query.addBindValue(isEnabled ? 1 : 0);
        query.addBindValue(isCreator ? 1 : 0);
        if (classId > 0)
            query.addBindValue(classId);
        else
            query.addBindValue(QVariant(QVariant::Int));
        query.addBindValue(studentId);
    } else {
        query.prepare("UPDATE tupitube_student SET studentname=?, name=?, password=?, is_enabled=?, is_creator=?, class_id=?, updated_at=datetime('now') WHERE student_id=?");
        query.addBindValue(studentname);
        query.addBindValue(name);
        query.addBindValue(password);
        query.addBindValue(isEnabled ? 1 : 0);
        query.addBindValue(isCreator ? 1 : 0);
        if (classId > 0)
            query.addBindValue(classId);
        else
            query.addBindValue(QVariant(QVariant::Int));
        query.addBindValue(studentId);
    }

    return query.exec();
}

bool DatabaseHandler::removeStudent(int studentId)
{
    QSqlQuery query;
    query.prepare("DELETE FROM tupitube_student WHERE student_id = ?");
    query.addBindValue(studentId);
    bool isOk = query.exec();
    if (!isOk) {
        QSqlError err = query.lastError();
        if (err.type() == QSqlError::StatementError && err.nativeErrorCode() == "19") {
            #ifdef TUP_DEBUG
                qWarning() << "[DatabaseHandler::removeStudent()] - Cannot delete student: owns projects or is referenced.";
            #endif
        } else {
            #ifdef TUP_DEBUG
                qWarning() << "[DatabaseHandler::removeStudent()] - Error:" << err.text();
            #endif
        }
    }

    return isOk;
}

int DatabaseHandler::getClassIdByName(const QString &name) const
{
    QSqlQuery query;
    query.prepare("SELECT class_id FROM tupitube_class WHERE name = ?");
    query.addBindValue(name);
    if (query.exec() && query.next())
        return query.value(0).toInt();

    return -1;
}

bool DatabaseHandler::studentnameExists(const QString &studentname) const
{
    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::studentnameExists()] - studentname:" << studentname;
    #endif

    QString sql = "SELECT COUNT(*) FROM tupitube_student WHERE studentname = '" + studentname + "'";
    QSqlQuery query(sql);
    
    if (query.first()) {
        return query.value(0).toInt() > 0;
    }

    return false;
}

// Collaboration management methods

QList<DatabaseHandler::ProjectRecord> DatabaseHandler::getAllProjects() const
{
    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::getAllProjects()]";
    #endif

    QList<ProjectRecord> projects;
    QString sql = "SELECT p.project_id, p.title, p.filename, p.student_id, u.studentname, p.description, "
                  "p.created_at, p.is_shared, p.class_id, c.name, p.period_id, per.name, p.group_project, "
                  "p.last_rendered_at, p.updated_at "
                  "FROM tupitube_project p "
                  "LEFT JOIN tupitube_student u ON p.student_id = u.student_id "
                  "LEFT JOIN tupitube_class c ON p.class_id = c.class_id "
                  "LEFT JOIN tupitube_period per ON p.period_id = per.period_id "
                  "ORDER BY p.created_at DESC";
    QSqlQuery query(sql);
    while (query.next()) {
        ProjectRecord record;
        record.projectId = query.value(0).toInt();
        record.title = query.value(1).toString();
        record.filename = query.value(2).toString();
        record.ownerId = query.value(3).toInt();
        record.ownerStudentname = query.value(4).toString();
        record.description = query.value(5).toString();
        record.createdAt = query.value(6).toString();
        record.isShared = query.value(7).toBool();
        record.classId = query.value(8).toInt();
        record.className = query.value(9).toString();
        record.periodId = query.value(10).toInt();
        record.periodName = query.value(11).toString();
        record.groupProject = query.value(12).toBool();
        record.lastRenderedAt = query.value(13).toString();
        record.updatedAt = query.value(14).toString();
        projects.append(record);
    }
    query.clear();
    #ifdef TUP_DEBUG
        qWarning() << "[DatabaseHandler::getAllProjects()] - Found" << projects.size() << "projects";
    #endif

    return projects;
}

DatabaseHandler::ProjectRecord DatabaseHandler::getProjectById(int projectId) const
{
    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::getProjectById()] - Searching for projectId:" << projectId;
    #endif

    ProjectRecord record;
    QString sql = "SELECT p.project_id, p.title, p.filename, p.student_id, u.studentname, p.description, "
                  "p.created_at, p.is_shared, p.class_id, c.name, p.period_id, per.name, p.group_project, "
                  "p.last_rendered_at, p.updated_at "
                  "FROM tupitube_project p "
                  "LEFT JOIN tupitube_student u ON p.student_id = u.student_id "
                  "LEFT JOIN tupitube_class c ON p.class_id = c.class_id "
                  "LEFT JOIN tupitube_period per ON p.period_id = per.period_id "
                  "WHERE p.project_id = :projectId";

    QSqlQuery query;
    query.prepare(sql);
    query.bindValue(":projectId", projectId);

    if (query.exec() && query.next()) {
        // Map the exact same 15 columns to the ProjectRecord struct
        record.projectId = query.value(0).toInt();
        record.title = query.value(1).toString();
        record.filename = query.value(2).toString();
        record.ownerId = query.value(3).toInt();
        record.ownerStudentname = query.value(4).toString();
        record.description = query.value(5).toString();
        record.createdAt = query.value(6).toString();
        record.isShared = query.value(7).toBool();
        record.classId = query.value(8).toInt();
        record.className = query.value(9).toString();
        record.periodId = query.value(10).toInt();
        record.periodName = query.value(11).toString();
        record.groupProject = query.value(12).toBool();
        record.lastRenderedAt = query.value(13).toString();
        record.updatedAt = query.value(14).toString();
    } else {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::getProjectById()] - Project not found or query failed for ID ->" << projectId;
        #endif
    }

    query.clear();

    #ifdef TUP_DEBUG
        if (record.projectId > 0) {
            qDebug() << "[DatabaseHandler::getProjectById()] - Successfully found project ->" << record.title;
        }
    #endif

    return record;
}

QList<DatabaseHandler::CollaboratorInfo> DatabaseHandler::getProjectCollaborators(int projectId) const
{
    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::getProjectCollaborators()] - projectId:" << projectId;
    #endif

    QList<CollaboratorInfo> collaborators;
    QString sql = "SELECT c.collaboration_id, c.student_id, u.studentname, u.name, c.permission_level "
                  "FROM tupitube_collaboration c "
                  "LEFT JOIN tupitube_student u ON c.student_id = u.student_id "
                  "WHERE c.project_id = " + QString::number(projectId) + " "
                  "ORDER BY u.studentname";
    QSqlQuery query(sql);

    while (query.next()) {
        CollaboratorInfo info;
        info.collaborationId = query.value(0).toInt();
        info.studentId = query.value(1).toInt();
        info.studentname = query.value(2).toString();
        info.name = query.value(3).toString();
        info.permissionLevel = query.value(4).toInt();
        collaborators.append(info);
    }

    #ifdef TUP_DEBUG
        qWarning() << "[DatabaseHandler::getProjectCollaborators()] - Found" << collaborators.size() << "collaborators";
    #endif

    return collaborators;
}

bool DatabaseHandler::addCollaborator(int projectId, int studentId, int permissionLevel)
{
    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::addCollaborator()] - projectId:" << projectId << "studentId:" << studentId;
    #endif

    // Check if collaboration already exists
    QString checkSql = "SELECT COUNT(*) FROM tupitube_collaboration WHERE project_id = " 
                       + QString::number(projectId) + " AND student_id = " + QString::number(studentId);
    QSqlQuery checkQuery(checkSql);
    if (checkQuery.first() && checkQuery.value(0).toInt() > 0) {
        #ifdef TUP_DEBUG
            qDebug() << "[DatabaseHandler::addCollaborator()] - Collaboration already exists";
        #endif
        return false;
    }

    QString sql = "INSERT INTO tupitube_collaboration (project_id, student_id, permission_level) VALUES (";
    sql += QString::number(projectId) + ", ";
    sql += QString::number(studentId) + ", ";
    sql += QString::number(permissionLevel) + ")";

    QSqlQuery query;
    bool isOk = query.exec(sql);

    if (isOk) {
        // Mark project as shared
        QString updateSql = "UPDATE tupitube_project SET is_shared = 1 WHERE project_id = " + QString::number(projectId);
        QSqlQuery updateQuery;
        updateQuery.exec(updateSql);
    }

    #ifdef TUP_DEBUG
        qWarning() << "[DatabaseHandler::addCollaborator()] - SQL:" << sql;
        if (!isOk)
            qWarning() << "[DatabaseHandler::addCollaborator()] - Error:" << query.lastError().text();
    #endif

    return isOk;
}

bool DatabaseHandler::removeCollaborator(int projectId, int studentId)
{
    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::removeCollaborator()] - projectId:" << projectId << "studentId:" << studentId;
    #endif

    QString sql = "DELETE FROM tupitube_collaboration WHERE project_id = " + QString::number(projectId) 
                  + " AND student_id = " + QString::number(studentId);

    QSqlQuery query;
    bool isOk = query.exec(sql);

    if (isOk) {
        // Check if project still has collaborators
        QString checkSql = "SELECT COUNT(*) FROM tupitube_collaboration WHERE project_id = " + QString::number(projectId);
        QSqlQuery checkQuery(checkSql);
        if (checkQuery.first() && checkQuery.value(0).toInt() == 0) {
            // No more collaborators, mark project as not shared
            QString updateSql = "UPDATE tupitube_project SET is_shared = 0 WHERE project_id = " + QString::number(projectId);
            QSqlQuery updateQuery;
            updateQuery.exec(updateSql);
        }
    }

    #ifdef TUP_DEBUG
        qWarning() << "[DatabaseHandler::removeCollaborator()] - SQL:" << sql;
        if (!isOk)
            qWarning() << "[DatabaseHandler::removeCollaborator()] - Error:" << query.lastError().text();
    #endif

    return isOk;
}

bool DatabaseHandler::createEmptyProject(const QString &title, const QString &description, int ownerId, 
                                          const QString &filename, const QList<int> &collaboratorIds, int periodId)
{
    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::createEmptyProject()] - title:" << title << "owner:" << ownerId;
    #endif

    bool isShared = !collaboratorIds.isEmpty();

    // class_id is optional. If owner has no class assigned, keep class_id as NULL.
    int classId = -1;
    {
        QSqlQuery classQuery;
        classQuery.prepare("SELECT class_id FROM tupitube_student WHERE student_id = ?");
        classQuery.addBindValue(ownerId);
        if (classQuery.exec() && classQuery.next()) {
            const QVariant value = classQuery.value(0);
            if (!value.isNull())
                classId = value.toInt();
        }
    }
    int groupProject = isShared ? 1 : 0;

    QSqlQuery query;
    query.prepare("INSERT INTO tupitube_project (title, description, student_id, filename, is_shared, class_id, period_id, group_project) "
                  "VALUES (?, ?, ?, ?, ?, ?, ?, ?)");
    query.addBindValue(title);
    query.addBindValue(description);
    query.addBindValue(ownerId);
    query.addBindValue(filename);
    query.addBindValue(isShared ? 1 : 0);
    if (classId > 0)
        query.addBindValue(classId);
    else
        query.addBindValue(QVariant(QVariant::Int));

    if (periodId > 0)
        query.addBindValue(periodId);
    else
        query.addBindValue(QVariant(QVariant::Int));

    query.addBindValue(groupProject);
    bool isOk = query.exec();

    if (!isOk) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::createEmptyProject()] - Error creating project:" << query.lastError().text();
        #endif
        return false;
    }

    // Get the newly created project ID
    int projectId = query.lastInsertId().toInt();

    // Add collaborators
    for (int studentId : collaboratorIds) {
        if (studentId != ownerId) {  // Don't add owner as collaborator
            addCollaborator(projectId, studentId);
        }
    }

    #ifdef TUP_DEBUG
        qWarning() << "[DatabaseHandler::createEmptyProject()] - Created project ID:" << projectId;
    #endif

    return true;
}

QString DatabaseHandler::getProjectFilename(int projectId) const
{
    QSqlQuery query;
    query.exec("SELECT filename FROM tupitube_project WHERE project_id = " + QString::number(projectId));
    if (query.next())
        return query.value(0).toString();

    return QString();
}

int DatabaseHandler::getProjectOwnerId(int projectId) const
{
    QSqlQuery query;
    query.exec("SELECT student_id FROM tupitube_project WHERE project_id = " + QString::number(projectId));
    if (query.next())
        return query.value(0).toInt();

    return -1;
}

QString DatabaseHandler::getOwnerStudentname(int projectId) const
{
    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::getOwnerStudentname()] - projectId:" << projectId;
    #endif

    QString sql = "SELECT u.studentname FROM tupitube_project p "
                  "LEFT JOIN tupitube_student u ON p.student_id = u.student_id "
                  "WHERE p.project_id = " + QString::number(projectId);
    QSqlQuery query(sql);
    if (query.next())
        return query.value(0).toString();

    return QString();
}

bool DatabaseHandler::deleteProject(int projectId)
{
    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::deleteProject()] - Deleting project ID:" << projectId;
    #endif

    QSqlDatabase db = QSqlDatabase::database();
    if (!db.transaction()) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::deleteProject()] - Could not start transaction:" << db.lastError().text();
        #endif

        return false;
    }

    auto executeProjectDelete = [&db, projectId](const QString &sql) {
        QSqlQuery query(db);
        if (!query.prepare(sql)) {
            #ifdef TUP_DEBUG
                qWarning() << "[DatabaseHandler::deleteProject()] - Could not prepare cleanup query:"
                           << query.lastError().text() << "SQL:" << sql;
            #endif
            return false;
        }

        const int parameterCount = sql.count('?');
        for (int i = 0; i < parameterCount; ++i)
            query.bindValue(i, projectId);

        if (!query.exec()) {
            #ifdef TUP_DEBUG
                qWarning() << "[DatabaseHandler::deleteProject()] - Cleanup query failed:"
                           << query.lastError().text() << "SQL:" << sql;
            #endif
            return false;
        }

        return true;
    };

    // Exported collections may be nested. Keep their IDs available through each
    // statement by using the same recursive project-collection query.
    const QString projectCollections =
        "WITH RECURSIVE project_collections(collection_id) AS ("
        "SELECT collection_id FROM tupitube_collection WHERE project_id = ? "
        "UNION SELECT child.collection_id FROM tupitube_collection child "
        "JOIN project_collections parent ON child.parent_id = parent.collection_id) ";

    bool success = true;
    success = success && executeProjectDelete(
        "DELETE FROM tupitube_project_event WHERE project_id = ?");

    // The command journal has a self-referencing dependency FK. Clear only the
    // intra-project dependency links before deleting that project's journal.
    success = success && executeProjectDelete(
        "UPDATE tupitube_project_command SET depends_on_command_id = NULL WHERE project_id = ?");
    success = success && executeProjectDelete(
        "DELETE FROM tupitube_project_command WHERE project_id = ?");

    success = success && executeProjectDelete(
        "DELETE FROM tupitube_project_student WHERE project_id = ?");
    success = success && executeProjectDelete(
        "DELETE FROM tupitube_collaboration WHERE project_id = ?");
    success = success && executeProjectDelete(
        "DELETE FROM tupitube_grade WHERE project_id = ?");
    success = success && executeProjectDelete(
        "DELETE FROM tupitube_chat WHERE project_id = ?");

    success = success && executeProjectDelete(
        projectCollections +
        "DELETE FROM tupitube_work WHERE project_id = ? OR collection_id IN "
        "(SELECT collection_id FROM project_collections)");

    // Break parent/child collection references within the tree before removing
    // the project-owned collections; this also handles legacy RESTRICT FKs.
    success = success && executeProjectDelete(
        projectCollections +
        "UPDATE tupitube_collection SET parent_id = NULL WHERE collection_id IN "
        "(SELECT collection_id FROM project_collections)");
    success = success && executeProjectDelete(
        projectCollections +
        "DELETE FROM tupitube_collection WHERE collection_id IN "
        "(SELECT collection_id FROM project_collections)");

    QSqlQuery projectQuery(db);
    if (success && projectQuery.prepare("DELETE FROM tupitube_project WHERE project_id = ?")) {
        projectQuery.bindValue(0, projectId);
        success = projectQuery.exec() && projectQuery.numRowsAffected() > 0;
    } else {
        #ifdef TUP_DEBUG
            success = false;
            if (projectQuery.lastError().isValid()) {
                qWarning() << "[DatabaseHandler::deleteProject()] - Could not prepare project deletion:"
                           << projectQuery.lastError().text();
            }
        #endif
    }

    if (success && db.commit()) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::deleteProject()] - Project deleted successfully";
        #endif
        return true;
    } else {
        db.rollback();
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::deleteProject()] - Failed to delete project:"
                       << projectQuery.lastError().text();
        #endif
        return false;
    }
}

bool DatabaseHandler::saveChatMessage(int projectId, int studentId, const QString &studentname, 
                                      const QString &message, const QString &messageType)
{
    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::saveChatMessage()] - Student:" << studentname << "Type:" << messageType;
    #endif

    QSqlQuery query;
    query.prepare("INSERT INTO tupitube_chat (project_id, student_id, studentname, message, message_type) "
                  "VALUES (:projectId, :studentId, :studentname, :message, :messageType)");
    
    if (projectId > 0)
        query.bindValue(":projectId", projectId);
    else
        query.bindValue(":projectId", QVariant(QVariant::Int));  // NULL for global chat
    
    query.bindValue(":studentId", studentId);
    query.bindValue(":studentname", studentname);
    query.bindValue(":message", message);
    query.bindValue(":messageType", messageType);

    if (!query.exec()) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::saveChatMessage()] - Error:" << query.lastError().text();
        #endif
        return false;
    }

    return true;
}

QList<DatabaseHandler::ChatMessage> DatabaseHandler::getChatHistory(int projectId, int limit) const
{
    QList<ChatMessage> messages;

    QString sql = "SELECT chat_id, project_id, student_id, studentname, message, message_type, created_at "
                  "FROM tupitube_chat ";
    
    if (projectId > 0)
        sql += "WHERE project_id = " + QString::number(projectId) + " ";
    
    sql += "ORDER BY created_at DESC LIMIT " + QString::number(limit);

    QSqlQuery query;
    query.exec(sql);

    while (query.next()) {
        ChatMessage msg;
        msg.chatId = query.value(0).toInt();
        msg.projectId = query.value(1).toInt();
        msg.studentId = query.value(2).toInt();
        msg.studentname = query.value(3).toString();
        msg.message = query.value(4).toString();
        msg.messageType = query.value(5).toString();
        msg.createdAt = query.value(6).toString();
        messages.append(msg);
    }

    return messages;
}

QList<DatabaseHandler::ChatMessage> DatabaseHandler::getChatHistoryByDate(const QString &fromDate, const QString &toDate) const
{
    QList<ChatMessage> messages;

    QSqlQuery query;
    query.prepare("SELECT chat_id, project_id, student_id, studentname, message, message_type, created_at "
                  "FROM tupitube_chat "
                  "WHERE created_at >= :fromDate AND created_at <= :toDate "
                  "ORDER BY created_at DESC");
    query.bindValue(":fromDate", fromDate);
    query.bindValue(":toDate", toDate);
    query.exec();

    while (query.next()) {
        ChatMessage msg;
        msg.chatId = query.value(0).toInt();
        msg.projectId = query.value(1).toInt();
        msg.studentId = query.value(2).toInt();
        msg.studentname = query.value(3).toString();
        msg.message = query.value(4).toString();
        msg.messageType = query.value(5).toString();
        msg.createdAt = query.value(6).toString();
        messages.append(msg);
    }

    return messages;
}

bool DatabaseHandler::clearChatHistory(int projectId)
{
    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::clearChatHistory()] - Project ID:" << projectId;
    #endif

    QSqlQuery query;
    QString sql;
    
    if (projectId > 0)
        sql = "DELETE FROM tupitube_chat WHERE project_id = " + QString::number(projectId);
    else
        sql = "DELETE FROM tupitube_chat";

    if (!query.exec(sql)) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::clearChatHistory()] - Error:" << query.lastError().text();
        #endif
        return false;
    }

    return true;
}

// === Class and Period Management ===
QList<DatabaseHandler::ClassInfo> DatabaseHandler::getAllClasses() const {
    QList<ClassInfo> list;
    QSqlQuery query("SELECT class_id, name, year, description FROM tupitube_class ORDER BY year DESC, name ASC");
    while (query.next()) {
        ClassInfo c;
        c.classId = query.value(0).toInt();
        c.name = query.value(1).toString();
        c.year = query.value(2).toInt();
        c.description = query.value(3).toString();
        list.append(c);
    }

    return list;
}

bool DatabaseHandler::addClass(const QString &name, int year, const QString &description) {
    QSqlQuery query;
    query.prepare("INSERT INTO tupitube_class (name, year, description) VALUES (?, ?, ?)");
    query.addBindValue(name);
    query.addBindValue(year);
    query.addBindValue(description);

    return query.exec();
}

bool DatabaseHandler::updateClass(int classId, const QString &name, int year, const QString &description) {
    QSqlQuery query;
    query.prepare("UPDATE tupitube_class SET name=?, year=?, description=? WHERE class_id=?");
    query.addBindValue(name);
    query.addBindValue(year);
    query.addBindValue(description);
    query.addBindValue(classId);

    return query.exec();
}

bool DatabaseHandler::removeClass(int classId) {
    QSqlQuery query;
    query.prepare("DELETE FROM tupitube_class WHERE class_id=?");
    query.addBindValue(classId);

    return query.exec();
}

bool DatabaseHandler::classHasStudents(int classId) const {
    QSqlQuery query;
    query.prepare("SELECT COUNT(*) FROM tupitube_student WHERE class_id = ?");
    query.addBindValue(classId);
    if (query.exec() && query.next())
        return query.value(0).toInt() > 0;

    return false;
}

bool DatabaseHandler::classHasProjects(int classId) const {
    QSqlQuery query;
    query.prepare("SELECT COUNT(*) FROM tupitube_project WHERE class_id = ?");
    query.addBindValue(classId);
    if (query.exec() && query.next())
        return query.value(0).toInt() > 0;

    return false;
}

int DatabaseHandler::getStudentCountForClass(int classId) const {
    QSqlQuery query;
    query.prepare("SELECT COUNT(*) FROM tupitube_student WHERE class_id = ?");
    query.addBindValue(classId);
    if (query.exec() && query.next())
        return query.value(0).toInt();

    return 0;
}

QList<DatabaseHandler::PeriodInfo> DatabaseHandler::getAllPeriods() const {
    QList<PeriodInfo> list;
    QSqlQuery query("SELECT period_id, name, year, start_date, end_date FROM tupitube_period ORDER BY year DESC, name ASC");
    while (query.next()) {
        PeriodInfo p;
        p.periodId = query.value(0).toInt();
        p.name = query.value(1).toString();
        p.year = query.value(2).toInt();
        p.startDate = query.value(3).toString();
        p.endDate = query.value(4).toString();
        list.append(p);
    }

    return list;
}

bool DatabaseHandler::addPeriod(const QString &name, int year, const QString &startDate, const QString &endDate) {
    QSqlQuery query;
    query.prepare("INSERT INTO tupitube_period (name, year, start_date, end_date) VALUES (?, ?, ?, ?)");
    query.addBindValue(name);
    query.addBindValue(year);
    query.addBindValue(startDate);
    query.addBindValue(endDate);

    return query.exec();
}

bool DatabaseHandler::updatePeriod(int periodId, const QString &name, int year, const QString &startDate, const QString &endDate) {
    QSqlQuery query;
    query.prepare("UPDATE tupitube_period SET name=?, year=?, start_date=?, end_date=? WHERE period_id=?");
    query.addBindValue(name);
    query.addBindValue(year);
    query.addBindValue(startDate);
    query.addBindValue(endDate);
    query.addBindValue(periodId);

    return query.exec();
}

bool DatabaseHandler::removePeriod(int periodId) {
    QSqlQuery query;
    query.prepare("DELETE FROM tupitube_period WHERE period_id=?");
    query.addBindValue(periodId);

    return query.exec();
}

bool DatabaseHandler::periodHasProjects(int periodId) const {
    QSqlQuery query;
    query.prepare("SELECT COUNT(*) FROM tupitube_project WHERE period_id = ?");
    query.addBindValue(periodId);
    if (query.exec() && query.next())
        return query.value(0).toInt() > 0;

    return false;
}

// === Render support ===

DatabaseHandler::RenderProjectInfo DatabaseHandler::getProjectRenderInfo(int projectId) const
{
    RenderProjectInfo info;
    info.found = false;
    info.studentId = -1;

    QSqlQuery query;
    query.prepare("SELECT student_id, filename, title FROM tupitube_project WHERE project_id = ?");
    query.addBindValue(projectId);
    if (!query.exec() || !query.next()) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::getProjectRenderInfo()] - Project not found:" << projectId;
        #endif
        return info;
    }

    info.found = true;
    info.studentId = query.value(0).toInt();
    info.filename = query.value(1).toString();
    info.title = query.value(2).toString();

    return info;
}

bool DatabaseHandler::updateProjectLastRendered(int projectId)
{
    QSqlQuery query;
    query.prepare("UPDATE tupitube_project SET last_rendered_at = datetime('now') WHERE project_id = ?");
    query.addBindValue(projectId);
    bool ok = query.exec();
    #ifdef TUP_DEBUG
        if (!ok)
            qWarning() << "[DatabaseHandler::updateProjectLastRendered()] - Error:" << query.lastError().text();
    #endif

    return ok;
}

bool DatabaseHandler::touchProjectUpdatedAt(const QString &filename)
{
    QSqlQuery query;
    query.prepare("UPDATE tupitube_project SET updated_at = datetime('now') WHERE filename = ?");
    query.addBindValue(filename);
    bool ok = query.exec();
    #ifdef TUP_DEBUG
        if (!ok)
            qWarning() << "[DatabaseHandler::touchProjectUpdatedAt()] - Error:" << query.lastError().text();
    #endif

    return ok;
}

bool DatabaseHandler::renameProjectTitle(int projectId, const QString &newTitle)
{
    QSqlQuery query;
    query.prepare("UPDATE tupitube_project SET title = ?, updated_at = datetime('now') WHERE project_id = ?");
    query.addBindValue(newTitle);
    query.addBindValue(projectId);
    bool ok = query.exec();
    #ifdef TUP_DEBUG
        if (!ok)
            qWarning() << "[DatabaseHandler::renameProjectTitle()] - Error:" << query.lastError().text();
    #endif

    return ok;
}

// === Grade management ===

bool DatabaseHandler::saveGrade(int projectId, int studentId, int teacherStudentId,
                                 int periodId, int classId, const QString &grade,
                                 const QString &comments)
{
    #ifdef TUP_DEBUG
        qDebug() << "[DatabaseHandler::saveGrade()] - projectId:" << projectId
                 << "studentId:" << studentId << "grade:" << grade;
    #endif

    QSqlQuery query(db);

    // Check whether a grade record already exists for this key
    query.prepare("SELECT grade_id FROM tupitube_grade "
                  "WHERE project_id = ? AND student_id = ? AND teacher_student_id = ? "
                  "AND ((period_id = ?) OR (period_id IS NULL AND ? IS NULL)) "
                  "AND ((class_id = ?) OR (class_id IS NULL AND ? IS NULL))");
    query.addBindValue(projectId);
    query.addBindValue(studentId);
    query.addBindValue(teacherStudentId);
    if (periodId > 0)
        query.addBindValue(periodId);
    else
        query.addBindValue(QVariant(QVariant::Int));
    if (periodId > 0)
        query.addBindValue(periodId);
    else
        query.addBindValue(QVariant(QVariant::Int));

    if (classId > 0)
        query.addBindValue(classId);
    else
        query.addBindValue(QVariant(QVariant::Int));
    if (classId > 0)
        query.addBindValue(classId);
    else
        query.addBindValue(QVariant(QVariant::Int));

    if (!query.exec()) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::saveGrade()] - Error (select):" << query.lastError().text();
        #endif
        return false;
    }

    bool ok;
    if (query.next()) {
        // Record exists — update grade and comments
        QSqlQuery upd(db);
        upd.prepare("UPDATE tupitube_grade "
                    "SET grade = ?, comments = ?, updated_at = datetime('now') "
                    "WHERE project_id = ? AND student_id = ? AND teacher_student_id = ? "
                    "AND ((period_id = ?) OR (period_id IS NULL AND ? IS NULL)) "
                    "AND ((class_id = ?) OR (class_id IS NULL AND ? IS NULL))");
        upd.addBindValue(grade);
        upd.addBindValue(comments);
        upd.addBindValue(projectId);
        upd.addBindValue(studentId);
        upd.addBindValue(teacherStudentId);
        if (periodId > 0)
            upd.addBindValue(periodId);
        else
            upd.addBindValue(QVariant(QVariant::Int));
        if (periodId > 0)
            upd.addBindValue(periodId);
        else
            upd.addBindValue(QVariant(QVariant::Int));

        if (classId > 0)
            upd.addBindValue(classId);
        else
            upd.addBindValue(QVariant(QVariant::Int));
        if (classId > 0)
            upd.addBindValue(classId);
        else
            upd.addBindValue(QVariant(QVariant::Int));
        ok = upd.exec();
        #ifdef TUP_DEBUG
            if (!ok)
                qWarning() << "[DatabaseHandler::saveGrade()] - Error (update):" << upd.lastError().text();
        #endif
    } else {
        // No record yet — insert
        QSqlQuery ins(db);
        ins.prepare("INSERT INTO tupitube_grade "
                    "(project_id, student_id, teacher_student_id, period_id, class_id, "
                    " grade, comments, created_at, updated_at) "
                    "VALUES (?, ?, ?, ?, ?, ?, ?, datetime('now'), datetime('now'))");
        ins.addBindValue(projectId);
        ins.addBindValue(studentId);
        ins.addBindValue(teacherStudentId);
        if (periodId > 0)
            ins.addBindValue(periodId);
        else
            ins.addBindValue(QVariant(QVariant::Int));
        if (classId > 0)
            ins.addBindValue(classId);
        else
            ins.addBindValue(QVariant(QVariant::Int));
        ins.addBindValue(grade);
        ins.addBindValue(comments);
        ok = ins.exec();
        #ifdef TUP_DEBUG
            if (!ok)
                qWarning() << "[DatabaseHandler::saveGrade()] - Error (insert):" << ins.lastError().text();
        #endif
    }

    return ok;
}

DatabaseHandler::GradeInfo DatabaseHandler::getGrade(int projectId, int studentId) const
{
    GradeInfo info;
    info.found = false;
    info.gradeId = -1;
    info.grade = QString();

    QSqlQuery query(db);
    query.prepare("SELECT grade_id, grade, comments, updated_at FROM tupitube_grade "
                  "WHERE project_id = ? AND student_id = ? "
                  "ORDER BY updated_at DESC LIMIT 1");
    query.addBindValue(projectId);
    query.addBindValue(studentId);
    if (!query.exec() || !query.next())
        return info;

    info.found = true;
    info.gradeId = query.value(0).toInt();
    info.grade = query.value(1).toString();
    info.comments = query.value(2).toString();
    info.updatedAt = query.value(3).toString();

    return info;
}

DatabaseHandler::ProjectRevisionInfo DatabaseHandler::getProjectRevisionInfo(int projectId) const
{
    ProjectRevisionInfo info;

    QSqlDatabase connection = resolveDatabaseConnection(db);
    QSqlQuery query(connection);
    query.prepare("SELECT current_revision, snapshot_revision, saved_revision, snapshot_checksum, snapshot_updated_at "
                  "FROM tupitube_project WHERE project_id = ?");
    query.addBindValue(projectId);

    if (!query.exec()) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::getProjectRevisionInfo()] - Error:"
                       << query.lastError().text();
        #endif
        return info;
    }

    if (!query.next())
        return info;

    info.found = true;
    info.currentRevision = query.value(0).toLongLong();
    info.snapshotRevision = query.value(1).toLongLong();
    info.savedRevision = query.value(2).toLongLong();
    info.snapshotChecksum = query.value(3).toString();
    info.snapshotUpdatedAt = query.value(4).toString();

    return info;
}

bool DatabaseHandler::markProjectSaved(int projectId, qint64 *savedRevision)
{
    if (projectId <= 0)
        return false;

    QSqlDatabase connection = resolveDatabaseConnection(db);
    if (!connection.isValid() || !connection.isOpen()) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::markProjectSaved()] - No open database connection";
        #endif
        return false;
    }

    // Be defensive with upgraded installations. createDatabaseSchema() normally
    // performs this migration at startup, but ProjectManager owns a separate
    // DatabaseHandler instance and may resolve the shared/default connection.
    // Ensure the column exists on the actual connection used for this update.
    QSqlRecord projectRecord = connection.record(QStringLiteral("tupitube_project"));
    if (projectRecord.indexOf(QStringLiteral("saved_revision")) < 0) {
        QSqlQuery migrationQuery(connection);
        if (!migrationQuery.exec(
                "ALTER TABLE tupitube_project "
                "ADD COLUMN saved_revision INTEGER NOT NULL DEFAULT 0")) {
            #ifdef TUP_DEBUG
                qWarning() << "[DatabaseHandler::markProjectSaved()] - Cannot add saved_revision:"
                           << migrationQuery.lastError().text();
            #endif
            return false;
        }
        if (!migrationQuery.exec(
                "UPDATE tupitube_project SET saved_revision = current_revision")) {
            #ifdef TUP_DEBUG
                qWarning() << "[DatabaseHandler::markProjectSaved()] - Cannot initialize saved_revision:"
                           << migrationQuery.lastError().text();
            #endif
            return false;
        }
    }

    if (!connection.transaction()) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::markProjectSaved()] - Cannot start transaction:"
                       << connection.lastError().text();
        #endif
        return false;
    }

    QSqlQuery updateQuery(connection);
    updateQuery.prepare("UPDATE tupitube_project "
                        "SET saved_revision = current_revision, updated_at = datetime('now') "
                        "WHERE project_id = ?");
    updateQuery.addBindValue(projectId);

    if (!updateQuery.exec()) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::markProjectSaved()] - Update failed:"
                       << updateQuery.lastError().text();
        #endif
        updateQuery.finish();
        connection.rollback();
        return false;
    }

    if (updateQuery.numRowsAffected() != 1) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::markProjectSaved()] - Unexpected affected row count:"
                       << updateQuery.numRowsAffected() << "projectId:" << projectId;
        #endif
        updateQuery.finish();
        connection.rollback();
        return false;
    }
    updateQuery.finish();

    QSqlQuery readQuery(connection);
    readQuery.prepare("SELECT saved_revision FROM tupitube_project WHERE project_id = ?");
    readQuery.addBindValue(projectId);
    if (!readQuery.exec() || !readQuery.next()) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::markProjectSaved()] - Readback failed:"
                       << readQuery.lastError().text();
        #endif
        readQuery.finish();
        connection.rollback();
        return false;
    }

    const qint64 revision = readQuery.value(0).toLongLong();
    readQuery.finish();

    if (!connection.commit()) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::markProjectSaved()] - Commit failed:"
                       << connection.lastError().text();
        #endif
        connection.rollback();
        return false;
    }

    if (savedRevision)
        *savedRevision = revision;

    return true;
}

DatabaseHandler::ProjectCommandRecord DatabaseHandler::getProjectCommand(
    int projectId, const QString &commandId) const
{
    ProjectCommandRecord record;

    if (projectId <= 0 || commandId.isEmpty())
        return record;

    QSqlDatabase connection = resolveDatabaseConnection(db);
    QSqlQuery query(connection);
    query.prepare("SELECT project_id, command_id, student_id, client_id, command_type, "
                  "base_revision, depends_on_command_id, request_hash, status, error_code, "
                  "message, committed_revision, created_at, updated_at, completed_at "
                  "FROM tupitube_project_command WHERE project_id = ? AND command_id = ?");
    query.addBindValue(projectId);
    query.addBindValue(commandId);

    if (!query.exec()) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::getProjectCommand()] - Error:" << query.lastError().text();
        #endif
        return record;
    }

    if (!query.next())
        return record;

    record.found = true;
    record.projectId = query.value(0).toInt();
    record.commandId = query.value(1).toString();
    record.studentId = query.value(2).isNull() ? -1 : query.value(2).toInt();
    record.clientId = query.value(3).toString();
    record.commandType = query.value(4).toString();
    record.baseRevision = query.value(5).toLongLong();
    record.dependsOnCommandId = query.value(6).toString();
    record.requestHash = query.value(7).toString();
    record.status = query.value(8).toString();
    record.errorCode = query.value(9).toString();
    record.message = query.value(10).toString();
    record.committedRevision = query.value(11).isNull() ? -1 : query.value(11).toLongLong();
    record.createdAt = query.value(12).toString();
    record.updatedAt = query.value(13).toString();
    record.completedAt = query.value(14).toString();
    return record;
}

DatabaseHandler::ProjectEventRecord DatabaseHandler::getProjectEventByCommand(
    int projectId, const QString &commandId) const
{
    ProjectEventRecord event;

    const QString normalizedCommandId = commandId.trimmed();
    if (projectId <= 0 || normalizedCommandId.isEmpty())
        return event;

    QSqlDatabase connection = resolveDatabaseConnection(db);
    QSqlQuery query(connection);
    query.prepare("SELECT event_uuid, project_id, command_id, revision, event_index, "
                  "event_type, payload, created_at "
                  "FROM tupitube_project_event "
                  "WHERE project_id = ? AND command_id = ? "
                  "ORDER BY revision DESC, event_index DESC LIMIT 1");
    query.addBindValue(projectId);
    query.addBindValue(normalizedCommandId);

    if (!query.exec()) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::getProjectEventByCommand()] - Error:"
                       << query.lastError().text();
        #endif
        return event;
    }

    if (!query.next())
        return event;

    event.eventUuid = query.value(0).toString();
    event.projectId = query.value(1).toInt();
    event.commandId = query.value(2).toString();
    event.revision = query.value(3).toLongLong();
    event.eventIndex = query.value(4).toInt();
    event.eventType = query.value(5).toString();
    event.payload = query.value(6).toString();
    event.createdAt = query.value(7).toString();

    return event;
}

QList<DatabaseHandler::ProjectEventRecord> DatabaseHandler::getProjectEventsAfter(
    int projectId, qint64 revision, int eventIndex, int limit) const
{
    QList<ProjectEventRecord> events;

    if (projectId <= 0 || revision < 0 || limit <= 0)
        return events;

    QSqlDatabase connection = resolveDatabaseConnection(db);
    QSqlQuery query(connection);

    if (eventIndex < 0) {
        query.prepare("SELECT event_uuid, project_id, command_id, revision, event_index, "
                      "event_type, payload, created_at "
                      "FROM tupitube_project_event "
                      "WHERE project_id = ? AND revision > ? "
                      "ORDER BY revision ASC, event_index ASC LIMIT ?");
        query.addBindValue(projectId);
        query.addBindValue(revision);
        query.addBindValue(limit);
    } else {
        query.prepare("SELECT event_uuid, project_id, command_id, revision, event_index, "
                      "event_type, payload, created_at "
                      "FROM tupitube_project_event "
                      "WHERE project_id = ? "
                      "AND (revision > ? OR (revision = ? AND event_index > ?)) "
                      "ORDER BY revision ASC, event_index ASC LIMIT ?");
        query.addBindValue(projectId);
        query.addBindValue(revision);
        query.addBindValue(revision);
        query.addBindValue(eventIndex);
        query.addBindValue(limit);
    }

    if (!query.exec()) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::getProjectEventsAfter()] - Error:"
                       << query.lastError().text();
        #endif
        return events;
    }

    while (query.next()) {
        ProjectEventRecord event;
        event.eventUuid = query.value(0).toString();
        event.projectId = query.value(1).toInt();
        event.commandId = query.value(2).toString();
        event.revision = query.value(3).toLongLong();
        event.eventIndex = query.value(4).toInt();
        event.eventType = query.value(5).toString();
        event.payload = query.value(6).toString();
        event.createdAt = query.value(7).toString();
        events.append(event);
    }

    return events;
}

bool DatabaseHandler::insertProjectCommand(int projectId, const QString &commandId,
                                           int studentId, const QString &clientId,
                                           const QString &commandType, qint64 baseRevision,
                                           const QString &dependsOnCommandId,
                                           const QString &requestHash, const QString &status)
{
    if (projectId <= 0 || commandId.isEmpty() || baseRevision < 0)
        return false;

    QSqlDatabase connection = resolveDatabaseConnection(db);
    QSqlQuery query(connection);
    query.prepare("INSERT INTO tupitube_project_command "
                  "(project_id, command_id, student_id, client_id, command_type, base_revision, "
                  " depends_on_command_id, request_hash, status, created_at, updated_at) "
                  "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, datetime('now'), datetime('now'))");
    query.addBindValue(projectId);
    query.addBindValue(commandId);
    query.addBindValue(studentId > 0 ? QVariant(studentId) : QVariant(QVariant::Int));
    query.addBindValue(clientId.isEmpty() ? QVariant(QVariant::String) : QVariant(clientId));
    query.addBindValue(commandType.isEmpty() ? QVariant(QVariant::String) : QVariant(commandType));
    query.addBindValue(baseRevision);
    query.addBindValue(dependsOnCommandId.isEmpty() ? QVariant(QVariant::String) : QVariant(dependsOnCommandId));
    query.addBindValue(requestHash.isEmpty() ? QVariant(QVariant::String) : QVariant(requestHash));
    query.addBindValue(status);

    if (!query.exec()) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::insertProjectCommand()] - Error:" << query.lastError().text();
        #endif
        return false;
    }

    return true;
}

bool DatabaseHandler::reconcileInterruptedProjectCommands(int projectId, int *reconciledCount)
{
    if (reconciledCount)
        *reconciledCount = 0;
    if (projectId <= 0)
        return false;

    QSqlDatabase connection = resolveDatabaseConnection(db);
    if (!connection.isValid() || !connection.isOpen() || !connection.transaction())
        return false;

    // A coherent, already-verified archive is the recovery boundary. If
    // SQLite's project revisions disagree, do not change the command journal.
    QSqlQuery revisionQuery(connection);
    revisionQuery.prepare("SELECT current_revision, snapshot_revision "
                          "FROM tupitube_project WHERE project_id = ?");
    revisionQuery.addBindValue(projectId);
    if (!revisionQuery.exec() || !revisionQuery.next()
            || revisionQuery.value(0).toLongLong() != revisionQuery.value(1).toLongLong()) {
        revisionQuery.finish();
        connection.rollback();
        return false;
    }
    revisionQuery.finish();

    // A nonterminal record with an event is inconsistent with the atomic
    // commit protocol: do not guess whether it should be committed or failed.
    QSqlQuery conflictQuery(connection);
    conflictQuery.prepare(
        "SELECT 1 FROM tupitube_project_command AS c "
        "WHERE c.project_id = ? AND c.status IN ('received','queued','processing') "
        "AND EXISTS (SELECT 1 FROM tupitube_project_event AS e "
        "WHERE e.project_id = c.project_id AND e.command_id = c.command_id) LIMIT 1");
    conflictQuery.addBindValue(projectId);
    if (!conflictQuery.exec() || conflictQuery.next()) {
        conflictQuery.finish();
        connection.rollback();
        return false;
    }
    conflictQuery.finish();

    QSqlQuery updateQuery(connection);
    updateQuery.prepare(
        "UPDATE tupitube_project_command "
        "SET status = 'failed', error_code = 'interrupted_before_commit', "
        "message = 'Server interrupted before authoritative commit; operation was not committed.', "
        "committed_revision = NULL, updated_at = datetime('now'), "
        "completed_at = datetime('now') "
        "WHERE project_id = ? AND status IN ('received','queued','processing') "
        "AND NOT EXISTS (SELECT 1 FROM tupitube_project_event AS e "
        "WHERE e.project_id = tupitube_project_command.project_id "
        "AND e.command_id = tupitube_project_command.command_id)");
    updateQuery.addBindValue(projectId);
    if (!updateQuery.exec()) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::reconcileInterruptedProjectCommands()]"
                       << "Unable to resolve interrupted commands:" << updateQuery.lastError().text();
        #endif
        updateQuery.finish();
        connection.rollback();
        return false;
    }
    const int count = updateQuery.numRowsAffected();
    updateQuery.finish();

    if (!connection.commit()) {
        connection.rollback();
        return false;
    }

    if (reconciledCount)
        *reconciledCount = count;
    if (count > 0) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::reconcileInterruptedProjectCommands()]"
                   << "Interrupted commands resolved as failed:" << count
                   << "Project:" << projectId;
        #endif
    }

    return true;
}

bool DatabaseHandler::updateProjectCommandResult(int projectId, const QString &commandId,
                                                 const QString &status, const QString &errorCode,
                                                 const QString &message)
{
    if (projectId <= 0 || commandId.isEmpty() || status == QStringLiteral("committed"))
        return false;

    QSqlDatabase connection = resolveDatabaseConnection(db);
    QSqlQuery query(connection);
    query.prepare("UPDATE tupitube_project_command "
                  "SET status = ?, error_code = ?, message = ?, committed_revision = NULL, "
                  "updated_at = datetime('now'), completed_at = datetime('now') "
                  "WHERE project_id = ? AND command_id = ?");
    query.addBindValue(status);
    query.addBindValue(errorCode.isEmpty() ? QVariant(QVariant::String) : QVariant(errorCode));
    query.addBindValue(message.isEmpty() ? QVariant(QVariant::String) : QVariant(message));
    query.addBindValue(projectId);
    query.addBindValue(commandId);

    if (!query.exec()) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::updateProjectCommandResult()] - Error:" << query.lastError().text();
        #endif
        return false;
    }

    return query.numRowsAffected() == 1;
}

bool DatabaseHandler::finalizeCommittedProjectCommand(int projectId, const QString &commandId,
                                                      qint64 stagedRevision,
                                                      qint64 *committedRevision,
                                                      const QString &eventUuid,
                                                      const QString &eventType,
                                                      const QString &eventPayload,
                                                      const QString &snapshotChecksum)
{
    if (projectId <= 0 || commandId.isEmpty() || stagedRevision <= 0 || !committedRevision
        || eventUuid.isEmpty() || eventType.isEmpty() || snapshotChecksum.isEmpty())
        return false;

    *committedRevision = -1;

    QSqlDatabase connection = resolveDatabaseConnection(db);

    if (!connection.transaction()) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::finalizeCommittedProjectCommand()] - Cannot start transaction:"
                       << connection.lastError().text();
        #endif
        return false;
    }

    QSqlQuery revisionQuery(connection);
    revisionQuery.prepare("SELECT current_revision FROM tupitube_project WHERE project_id = ?");
    revisionQuery.addBindValue(projectId);
    if (!revisionQuery.exec() || !revisionQuery.next()) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::finalizeCommittedProjectCommand()] - Project revision lookup failed:"
                       << revisionQuery.lastError().text();
        #endif
        revisionQuery.finish();
        connection.rollback();
        return false;
    }

    const qint64 currentRevision = revisionQuery.value(0).toLongLong();
    const qint64 nextRevision = currentRevision + 1;
    revisionQuery.finish();

    if (stagedRevision != nextRevision) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::finalizeCommittedProjectCommand()] - Staged revision mismatch."
                       << "Expected:" << nextRevision << "Staged:" << stagedRevision;
        #endif
        connection.rollback();
        return false;
    }

    QSqlQuery projectQuery(connection);
    projectQuery.prepare("UPDATE tupitube_project SET current_revision = ?, snapshot_revision = ?, "
                         "snapshot_checksum = ?, snapshot_updated_at = datetime('now'), "
                         "updated_at = datetime('now') WHERE project_id = ? AND current_revision = ?");
    projectQuery.addBindValue(nextRevision);
    projectQuery.addBindValue(nextRevision);
    projectQuery.addBindValue(snapshotChecksum.isEmpty() ? QVariant(QVariant::String) : QVariant(snapshotChecksum));
    projectQuery.addBindValue(projectId);
    projectQuery.addBindValue(currentRevision);

    if (!projectQuery.exec() || projectQuery.numRowsAffected() != 1) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::finalizeCommittedProjectCommand()] - Project revision update failed:"
                       << projectQuery.lastError().text();
        #endif
        projectQuery.finish();
        connection.rollback();
        return false;
    }
    projectQuery.finish();

    QSqlQuery commandQuery(connection);
    commandQuery.prepare("UPDATE tupitube_project_command "
                         "SET status = 'committed', error_code = NULL, message = NULL, "
                         "committed_revision = ?, updated_at = datetime('now'), completed_at = datetime('now') "
                         "WHERE project_id = ? AND command_id = ? AND status <> 'committed'");
    commandQuery.addBindValue(nextRevision);
    commandQuery.addBindValue(projectId);
    commandQuery.addBindValue(commandId);

    if (!commandQuery.exec() || commandQuery.numRowsAffected() != 1) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::finalizeCommittedProjectCommand()] - Command update failed:"
                       << commandQuery.lastError().text();
        #endif
        commandQuery.finish();
        connection.rollback();
        return false;
    }
    commandQuery.finish();

    QSqlQuery eventQuery(connection);
    eventQuery.prepare("INSERT INTO tupitube_project_event "
                       "(event_uuid, project_id, command_id, revision, event_index, event_type, payload, created_at) "
                       "VALUES (?, ?, ?, ?, 0, ?, ?, datetime('now'))");
    eventQuery.addBindValue(eventUuid);
    eventQuery.addBindValue(projectId);
    eventQuery.addBindValue(commandId);
    eventQuery.addBindValue(nextRevision);
    eventQuery.addBindValue(eventType);
    eventQuery.addBindValue(eventPayload.isEmpty()
        ? QVariant(QVariant::String) : QVariant(eventPayload));

    if (!eventQuery.exec() || eventQuery.numRowsAffected() != 1) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::finalizeCommittedProjectCommand()] - Event insert failed:"
                       << eventQuery.lastError().text();
        #endif
        eventQuery.finish();
        connection.rollback();
        return false;
    }
    eventQuery.finish();

    if (!connection.commit()) {
        #ifdef TUP_DEBUG
            qWarning() << "[DatabaseHandler::finalizeCommittedProjectCommand()] - Commit failed:"
                       << connection.lastError().text();
        #endif
        connection.rollback();
        return false;
    }

    *committedRevision = nextRevision;

    return true;
}

int DatabaseHandler::getProjectIdFromFilename(const QString &filename)
{
    QSqlQuery query;
    query.prepare("SELECT project_id FROM tupitube_project WHERE filename = :filename");
    query.bindValue(":filename", filename);

    if (query.exec() && query.next()) {
        return query.value(0).toInt();
    }

    return -1; // Return -1 if not found
}
