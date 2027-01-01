# Changelog

## [1.5.1](https://github.com/PowerofPython/runner-dashboard/compare/v1.5.0...v1.5.1) (2027-01-01)


### Bug fixes

* **display:** show tenths in the year's miles ([f1df31b](https://github.com/PowerofPython/runner-dashboard/commit/f1df31bb7c1eb49444bb70ac43add34bdd573828))

## [1.5.0](https://github.com/PowerofPython/runner-dashboard/compare/v1.4.0...v1.5.0) (2027-01-01)


### Features

* **display:** put this month's miles on top ([3247fc6](https://github.com/PowerofPython/runner-dashboard/commit/3247fc616632a5ac18708396b4dc4a1f81f99e74))

## [1.4.0](https://github.com/PowerofPython/runner-dashboard/compare/v1.3.0...v1.4.0) (2026-12-23)


### Features

* **goal:** make the goal optional, per week, month or year ([874237a](https://github.com/PowerofPython/runner-dashboard/commit/874237a7f3602b9fc719f68417001a2d9236b055))

## [1.3.0](https://github.com/PowerofPython/runner-dashboard/compare/v1.2.1...v1.3.0) (2026-12-23)


### Features

* **display:** show an uploaded picture beside the miles ([9c3bfb7](https://github.com/PowerofPython/runner-dashboard/commit/9c3bfb7f27ebd0931e72e5c61451d45000ce83cc))
* **display:** show the firmware version on the screen ([a0957aa](https://github.com/PowerofPython/runner-dashboard/commit/a0957aa15ab66e60d6f4f5e4e7c7065cd9b8f788))

## [1.2.1](https://github.com/PowerofPython/runner-dashboard/compare/v1.2.0...v1.2.1) (2026-12-17)


### Bug fixes

* **tools:** check OAuth state in the Strava sign-in helper ([ccb438d](https://github.com/PowerofPython/runner-dashboard/commit/ccb438d6a9c2251c39936a61e216d46613e30a89))

## [1.2.0](https://github.com/PowerofPython/runner-dashboard/compare/v1.1.0...v1.2.0) (2026-12-17)


### Features

* **ota:** roll back an update that can't get online ([3b77894](https://github.com/PowerofPython/runner-dashboard/commit/3b77894502cc6c9c7608c2d7be676610cc77ea88))


### Bug fixes

* **display:** power the panel through the HAT's PWR pin ([2796a12](https://github.com/PowerofPython/runner-dashboard/commit/2796a12fd7fc48e9ae488a99896adaaa4ee29871))
* **ota:** only install firmware from this repo's releases ([61a3614](https://github.com/PowerofPython/runner-dashboard/commit/61a3614187ddb68a04a68eaa1c89a785cfd7976c))
* **settings:** block cross-site and rebinding requests to the settings page ([87e97a1](https://github.com/PowerofPython/runner-dashboard/commit/87e97a1c61e17486d32d3e85565329420faa9af8))
* **setup:** password-protect the setup Wi-Fi and restart into setup ([3f487d0](https://github.com/PowerofPython/runner-dashboard/commit/3f487d0b120dc15ad15dbb4af6a0e755f490485f))
* **setup:** reopen setup with a 3-second BOOT hold while running ([7d49e51](https://github.com/PowerofPython/runner-dashboard/commit/7d49e51ba228d78c3a5cac5a67bb9c0f98dd9594))
* **strava:** still show yearly stats when the latest run can't be read ([67416b8](https://github.com/PowerofPython/runner-dashboard/commit/67416b82f1d8cb83904472c00e652d5f0422af47))
* **wifi:** say why the Wi-Fi connection failed ([941c051](https://github.com/PowerofPython/runner-dashboard/commit/941c051d060dac11a6fe6884bcdf6409292f46e5))


### Documentation

* describe the setup password, rollback, and security model ([195af07](https://github.com/PowerofPython/runner-dashboard/commit/195af078bdcdb58cb44f89da9929b4a373ee16a2))

## [1.1.0](https://github.com/PowerofPython/runner-dashboard/compare/v1.0.1...v1.1.0) (2026-12-17)


### Features

* **settings:** change the goal from a page on the home Wi-Fi ([085ad5a](https://github.com/PowerofPython/runner-dashboard/commit/085ad5a31378c2da76709f48800e1047c81be5af))


### Bug fixes

* **strava:** use the new api-v3.strava.com base URL ([88904d5](https://github.com/PowerofPython/runner-dashboard/commit/88904d559e9938d1a8bb9bc1559883ecca087311))

## [1.0.1](https://github.com/PowerofPython/runner-dashboard/compare/v1.0.0...v1.0.1) (2026-12-14)


### Bug fixes

* **display:** keep the big number's comma clear of the progress bar ([e12d992](https://github.com/PowerofPython/runner-dashboard/commit/e12d992c8f17939c75ce972f51d61e0a95cab3ad))


### Documentation

* add a rendered display preview to the README ([1713ac6](https://github.com/PowerofPython/runner-dashboard/commit/1713ac6f313626c5419d1a0ab291790c2c7b3478))

## 1.0.0 (2026-12-14)


### Features

* **display:** draw yearly mileage dashboard on e-paper ([a717434](https://github.com/PowerofPython/runner-dashboard/commit/a7174346a6b4ba2d92f0609abcabc722c1065a59))
* **ota:** install newer firmware from GitHub releases ([a7fee47](https://github.com/PowerofPython/runner-dashboard/commit/a7fee478216e2bc2ba76f01eb6986abdb81302b5))
* poll Strava and redraw when stats change ([c51e02b](https://github.com/PowerofPython/runner-dashboard/commit/c51e02b327c9e548f6928e31f287b13dec9d6547))
* **setup:** add Wi-Fi setup page and on-device settings storage ([7591c29](https://github.com/PowerofPython/runner-dashboard/commit/7591c295bb098f554ed1914c0d7debe5fe3b39c7))
* **strava:** fetch year-to-date run stats and latest run ([b1b2c3a](https://github.com/PowerofPython/runner-dashboard/commit/b1b2c3a27e730c80178ee842944c42c651587d72))
* **tools:** add one-time Strava authorization helper ([f053a7b](https://github.com/PowerofPython/runner-dashboard/commit/f053a7b8ce362e3608fa112c9234be8ddb299058))


### Documentation

* document wiring, setup, and release process ([044b780](https://github.com/PowerofPython/runner-dashboard/commit/044b780cce0f5075ad476201d31c4a228c4a33a0))
