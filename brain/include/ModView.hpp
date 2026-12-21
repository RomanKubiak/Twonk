#pragma once

#include "ModMatrix.hpp"
#include "View.hpp"

#include <vector>

class Parameters;

/// @brief The MOD screen: the routes of the @ref ModMatrix, one row each.
///
/// A row is [source] [amount] [destination]: the source and destination are "- name +"
/// lists like every other choice in the UI, the amount a slider from -100% to +100%,
/// with the route's live output drawn under it.
class ModView : public View {
public:
    /// @brief Construct over the routes and the parameters they name (not owned).
    ModView(ModMatrix& matrix, Parameters& params);

    const char* name() const override { return "MOD"; }
    void draw(ImVec2 pos, ImVec2 size) override;

private:
    void refreshLists();   ///< @brief Rebuild the endpoint lists if the parameters changed.
    /// @brief Where @p key sits in @p list: 0 (OFF) for none, -1 when it is not listed.
    static int indexOf(const std::vector<ModMatrix::Endpoint>& list, const std::string& key);

    ModMatrix& matrix;                          ///< The routes (not owned).
    Parameters& params;                         ///< What they read and drive (not owned).
    std::vector<ModMatrix::Endpoint> sources;   ///< Cached: a couple of thousand entries.
    std::vector<ModMatrix::Endpoint> targets;   ///< Cached likewise.
    int listedSignals = -1;                     ///< ModMatrix::signalsSet then.
    int listedParams = -1;                      ///< Parameter count the lists were built for.
};
