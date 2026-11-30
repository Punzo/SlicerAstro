-- Database of the Virtual Observatory searches and retrievals of SlicerAstro
-- (<VO folder>/VO.sqlite). The only contract between the browser (C++, Qt
-- SQL) and the worker processes (Python, sqlite3). The browser creates and
-- migrates it (PRAGMA user_version = schema version; the migrations are in
-- qSlicerAstroVODatabase.cxx); the workers only open
-- it. Angles in degrees, wavelengths in metres, times in MJD (ObsCore units),
-- dates as ISO 8601 text (UTC).

-- TAP services with an ObsCore table (ivoa.obscore)
CREATE TABLE IF NOT EXISTS services (
  id INTEGER PRIMARY KEY,
  name TEXT NOT NULL,              -- short name, e.g. CADC
  title TEXT,                      -- e.g. Canadian Astronomy Data Centre
  url TEXT NOT NULL UNIQUE,        -- TAP base URL
  enabled INTEGER NOT NULL DEFAULT 1,
  builtin INTEGER NOT NULL DEFAULT 0,
  geometry TEXT,                   -- intersects (s_region) or contains (s_ra, s_dec); NULL: tried in this order
  mode TEXT NOT NULL DEFAULT 'sync', -- sync or async (UWS) queries
  note TEXT,                       -- e.g. what it holds, if downloads need an account
  account TEXT,                    -- the account the data need (JSON: kind, login, signup), NULL: none
  key TEXT,                        -- the name of the service in the list of SlicerAstro (services.json), NULL: added
  status TEXT,                     -- outcome of the last query: ok, error
  status_message TEXT,
  checked TEXT                     -- date of the last query
);

-- searches (the history of the browser)
CREATE TABLE IF NOT EXISTS searches (
  id INTEGER PRIMARY KEY,
  created TEXT NOT NULL,
  target TEXT,                     -- as typed: a name or coordinates
  ra REAL,                         -- centre (ICRS)
  dec REAL,
  radius REAL,
  product_type TEXT,               -- cube, image, spectrum or empty (any)
  em_min REAL,                     -- spectral range, NULL: any
  em_max REAL,
  spectral TEXT,                   -- the spectral filter as chosen (e.g. HI 21 cm, 500 - 1500 km/s)
  status TEXT                      -- running, done, failed, cancelled
);

-- outcome of a search on each service
CREATE TABLE IF NOT EXISTS search_services (
  search_id INTEGER NOT NULL REFERENCES searches(id) ON DELETE CASCADE,
  service_id INTEGER NOT NULL REFERENCES services(id) ON DELETE CASCADE,
  status TEXT,                     -- queued, running, done, failed, cancelled
  message TEXT,
  rows INTEGER,
  truncated INTEGER,               -- 1: more rows than the limit
  seconds REAL,
  PRIMARY KEY (search_id, service_id)
);

-- results of the searches: the ObsCore rows
CREATE TABLE IF NOT EXISTS results (
  id INTEGER PRIMARY KEY,
  search_id INTEGER NOT NULL REFERENCES searches(id) ON DELETE CASCADE,
  service_id INTEGER NOT NULL REFERENCES services(id) ON DELETE CASCADE,
  obs_publisher_did TEXT,
  obs_id TEXT,
  obs_collection TEXT,
  facility_name TEXT,
  instrument_name TEXT,
  target_name TEXT,
  dataproduct_type TEXT,
  calib_level INTEGER,
  s_ra REAL,
  s_dec REAL,
  s_fov REAL,
  s_resolution REAL,               -- arcsec
  s_region TEXT,
  em_min REAL,
  em_max REAL,
  em_res_power REAL,
  t_min REAL,
  t_max REAL,
  t_exptime REAL,                  -- s
  access_url TEXT,
  access_format TEXT,
  access_estsize INTEGER,          -- kB
  separation REAL,                 -- from the centre of the search
  columns TEXT,                    -- all the columns of the row (JSON)
  thumbnail TEXT,                  -- file in the thumbnails folder; '' none; NULL not looked for yet
  thumbnail_kind TEXT,             -- preview (of the data) or sky (survey image at the position)
  products_status TEXT,            -- DataLink: NULL not read, done, none, failed
  products_message TEXT
);
CREATE INDEX IF NOT EXISTS results_search ON results(search_id);

-- products of a result (DataLink rows), with the service descriptors (SODA)
CREATE TABLE IF NOT EXISTS products (
  id INTEGER PRIMARY KEY,
  result_id INTEGER NOT NULL REFERENCES results(id) ON DELETE CASCADE,
  semantics TEXT,                  -- #this, #preview, #thumbnail, #cutout, #package, ...
  description TEXT,
  content_type TEXT,
  content_length INTEGER,          -- bytes
  access_url TEXT,
  service_def TEXT,
  service TEXT,                    -- the service descriptor (JSON: access URL, standard, input parameters)
  error_message TEXT,
  token TEXT                       -- authenticated identifier of the data for the service (e.g. CASDA)
);
CREATE INDEX IF NOT EXISTS products_result ON products(result_id);

-- retrieved files (in the data folder of the VO folder)
CREATE TABLE IF NOT EXISTS files (
  id INTEGER PRIMARY KEY,
  result_id INTEGER REFERENCES results(id) ON DELETE SET NULL,
  product_id INTEGER REFERENCES products(id) ON DELETE SET NULL,
  path TEXT NOT NULL UNIQUE,       -- relative to the VO folder
  url TEXT,
  size INTEGER,                    -- bytes
  cutout TEXT,                     -- SODA parameters of a cutout (JSON), NULL: whole file
  did TEXT,                        -- provenance: publisher DID, service, collection
  service TEXT,
  collection TEXT,
  created TEXT,
  used TEXT                        -- last import into a scene
);

-- jobs (queue and history)
CREATE TABLE IF NOT EXISTS jobs (
  id INTEGER PRIMARY KEY,
  kind TEXT NOT NULL,              -- resolve, query, datalink, thumbnail, cutout, download
  title TEXT,
  parameters TEXT,                 -- JSON
  state TEXT NOT NULL,             -- queued, running, done, failed, cancelled
  message TEXT,
  progress INTEGER,
  created TEXT,
  finished TEXT
);
