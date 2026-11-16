#ifndef RM_DATADIR_H
#define RM_DATADIR_H

#include <QString>

namespace rm {

// The data folder (section 13, Files on disk): the RESTAURANT_DATA_DIR environment variable if it is set,
// otherwise %APPDATA%\RestaurantManager. The folder may not exist yet.
QString defaultDataDirectory();

} // namespace rm

#endif
