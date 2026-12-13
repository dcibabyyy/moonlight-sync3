// One small JSON file in the user's app data folder.
const { app } = require('electron')
const fs = require('fs')
const path = require('path')

const file = path.join(app.getPath('userData'), 'settings.json')
const defaults = { backdrop: 'auto', clock24: true, sponsors: true, youtube: {}, app: null } // app: see apps.js

let values = { ...defaults }
try {
  values = { ...defaults, ...JSON.parse(fs.readFileSync(file, 'utf8')) }
} catch {
  // First start, or a damaged file: the defaults do.
}

let timer = null
function save() {
  clearTimeout(timer)
  timer = null
  try {
    fs.mkdirSync(path.dirname(file), { recursive: true })
    fs.writeFileSync(`${file}.new`, JSON.stringify(values, null, 2))
    fs.renameSync(`${file}.new`, file)
  } catch (error) {
    console.error('settings were not saved', error.message)
  }
}

module.exports = {
  get: () => values,
  set(change) {
    values = { ...values, ...change }
    if (!timer) timer = setTimeout(save, 300)
    return values
  },
  flush: () => timer && save(),
}
