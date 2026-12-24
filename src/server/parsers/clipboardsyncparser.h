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
#ifndef CLIPBOARDSYNCPARSER_H
#define CLIPBOARDSYNCPARSER_H

#include <QXmlStreamReader>

class ClipboardSyncParser : public QXmlStreamReader
{
    public:
        ClipboardSyncParser();
        ClipboardSyncParser(const QString &xml);
        ~ClipboardSyncParser();

        bool parse();
        bool parse(const QString &xml);

        int sceneIndex() const;
        int firstLayer() const;
        int lastLayer() const;
        int firstFrame() const;
        int lastFrame() const;

    private:
        int m_sceneIndex;
        int m_firstLayer;
        int m_lastLayer;
        int m_firstFrame;
        int m_lastFrame;
};

#endif
