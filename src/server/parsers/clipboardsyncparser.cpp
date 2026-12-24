/***************************************************************************
 *   Project TupiTube Server                                               *
 *   Project Contact: info@tupitube.com                                    *
 *   Project Website: http://www.tupitube.com                              *
 *                                                                         *
 *   Developers:                                                           *
 *   2025:                                                                 *
 *    Utopian Lab Development Team                                         *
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
#include "clipboardsyncparser.h"

#include <QDebug>

ClipboardSyncParser::ClipboardSyncParser()
    : QXmlStreamReader(),
      m_sceneIndex(-1), m_firstLayer(-1), m_lastLayer(-1),
      m_firstFrame(-1), m_lastFrame(-1)
{
}

ClipboardSyncParser::ClipboardSyncParser(const QString &xml)
    : QXmlStreamReader(xml),
      m_sceneIndex(-1), m_firstLayer(-1), m_lastLayer(-1),
      m_firstFrame(-1), m_lastFrame(-1)
{
}

ClipboardSyncParser::~ClipboardSyncParser()
{
}

bool ClipboardSyncParser::parse()
{
    while (!atEnd()) {
        readNext();
        if (isStartElement()) {
            if (QXmlStreamReader::name().toString() == "clipboard_sync") {
                m_sceneIndex  = attributes().value("scene").toInt();
                m_firstLayer  = attributes().value("firstLayer").toInt();
                m_lastLayer   = attributes().value("lastLayer").toInt();
                m_firstFrame  = attributes().value("firstFrame").toInt();
                m_lastFrame   = attributes().value("lastFrame").toInt();
            }
        }
    }

    if (hasError()) {
        #ifdef TUP_DEBUG
            qDebug() << "[ClipboardSyncParser::parse()] - Parse error!";
        #endif
        return false;
    }

    return true;
}

bool ClipboardSyncParser::parse(const QString &xml)
{
    clear();
    addData(xml);
    return parse();
}

int ClipboardSyncParser::sceneIndex() const  { return m_sceneIndex; }
int ClipboardSyncParser::firstLayer() const  { return m_firstLayer; }
int ClipboardSyncParser::lastLayer() const   { return m_lastLayer; }
int ClipboardSyncParser::firstFrame() const  { return m_firstFrame; }
int ClipboardSyncParser::lastFrame() const   { return m_lastFrame; }
