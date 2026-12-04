#pragma once

#include "ui/model/ListModel.h"
#include "model/CcLabels.h"

// ListModel that exposes the map files scanned by CcLabels::scanMaps().
// Each row shows the display title derived from the filename
// (e.g. "OXI_CORAL.TXT" → "OXI CORAL").
class CcMapListModel : public ListModel {
public:
    explicit CcMapListModel(CcLabels &ccLabels) : _ccLabels(ccLabels) {}

    int rows()    const override { return _ccLabels.mapCount(); }
    int columns() const override { return 1; }

    void cell(int row, int column, StringBuilder &str) const override {
        if (row >= 0 && row < _ccLabels.mapCount()) {
            str(_ccLabels.mapInfo(row).title);
        }
    }

    void edit(int /*row*/, int /*column*/, int /*value*/, bool /*shift*/) override {}

private:
    CcLabels &_ccLabels;
};
